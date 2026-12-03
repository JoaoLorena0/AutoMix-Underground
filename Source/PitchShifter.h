#pragma once
// Pitch shifter de voz com controle de formante independente.
//
// Vocoder de fase (STFT, janela Hann, sobreposicao 8x) com envelope espectral por cepstro:
//   1) separa cada quadro em envelope (formantes = "tamanho da garganta") e excitacao (as harmonicas);
//   2) move so a excitacao pela razao do pitch (frequencia verdadeira de cada bin, fase acumulada);
//   3) reaplica o envelope deslocado pela razao do formante.
// Assim: pitch +5 / formante 0 = mesma pessoa cantando mais agudo; pitch +7 / formante +7 = esquilo;
// pitch 0 / formante -3 = mesma nota com garganta maior (voz mais "grossa").

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <complex>
#include <cmath>

namespace amu
{

class PitchShifter
{
public:
    void prepare (double fs)
    {
        sr = fs;
        order = fs > 60000.0 ? 12 : 11;            // 4096 em 88/96 kHz, 2048 em 44/48 kHz
        N = 1 << order;
        hop = N / osamp;
        fft = std::make_unique<juce::dsp::FFT> (order);
        invScaleCached = -1.0f;
        win.assign ((size_t) N, 0.0f);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) N);
        // ganho de reconstrucao: soma de janela^2 sobreposta
        double s = 0; for (int i = 0; i < N; i += hop) s += (double) win[(size_t) i] * win[(size_t) i];
        double s2 = 0; for (int i = 0; i < N; ++i) s2 += (double) win[(size_t) i] * win[(size_t) i];
        olaGain = (float) (1.0 / (s2 / hop));
        (void) s;
        const int H = N / 2 + 1;
        for (auto* v : { &lastPhase, &sumPhase, &mag, &freq, &env, &synMag, &synFreq }) v->assign ((size_t) H, 0.0f);
        inFifo.assign ((size_t) N, 0.0f);
        outAcc.assign ((size_t) (2 * N), 0.0f);
        outFifo.assign ((size_t) N, 0.0f);
        buf.assign ((size_t) N, {});
        cep.assign ((size_t) N, {});
        spec.assign ((size_t) N, {});
        lifter = std::max (8, (int) std::lround (fs * 0.0014));   // ~1,4 ms: abaixo do periodo de qualquer voz cantada
        reset();
    }

    void reset()
    {
        std::fill (inFifo.begin(), inFifo.end(), 0.0f);
        std::fill (outAcc.begin(), outAcc.end(), 0.0f);
        std::fill (outFifo.begin(), outFifo.end(), 0.0f);
        std::fill (lastPhase.begin(), lastPhase.end(), 0.0f);
        std::fill (sumPhase.begin(), sumPhase.end(), 0.0f);
        rover = N - hop;
    }

    int latency() const { return N - hop; }

    // semitons de pitch e de formante (ambos -12..+12). Processa em mono e escreve nos dois lados.
    void process (float* L, float* R, int n, float pitchSt, float formantSt)
    {
        const float ratio = std::pow (2.0f, pitchSt / 12.0f);
        const float fRatio = std::pow (2.0f, formantSt / 12.0f);
        const int inLat = N - hop;
        for (int i = 0; i < n; ++i)
        {
            const float x = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
            inFifo[(size_t) rover] = x;
            const float y = outFifo[(size_t) (rover - inLat)];
            L[i] = y;
            if (R != nullptr) R[i] = y;
            if (++rover >= N)
            {
                rover = inLat;
                frame (ratio, fRatio);
            }
        }
    }

private:
    void frame (float ratio, float fRatio)
    {
        const float pi2 = 2.0f * juce::MathConstants<float>::pi;
        const float expct = pi2 * (float) hop / (float) N;
        const int H = N / 2 + 1;

        for (int k = 0; k < N; ++k) buf[(size_t) k] = { inFifo[(size_t) k] * win[(size_t) k], 0.0f };
        fft->perform (buf.data(), spec.data(), false);
        std::swap (buf, spec);

        // analise: magnitude e frequencia verdadeira (em bins)
        for (int k = 0; k < H; ++k)
        {
            const auto c = buf[(size_t) k];
            const float m = std::abs (c);
            const float ph = std::arg (c);
            float d = ph - lastPhase[(size_t) k];
            lastPhase[(size_t) k] = ph;
            d -= (float) k * expct;
            d -= pi2 * std::round (d / pi2);
            mag[(size_t) k] = m;
            freq[(size_t) k] = (float) k + d * (float) osamp / pi2;
        }

        // envelope espectral por cepstro (log da magnitude -> passa-baixa na quefrencia)
        for (int k = 0; k < N; ++k)
        {
            const int kk = k < H ? k : N - k;
            cep[(size_t) k] = { std::log (mag[(size_t) kk] + 1.0e-7f), 0.0f };
        }
        fft->perform (cep.data(), spec.data(), false);
        std::swap (cep, spec);
        for (int q = 0; q < N; ++q)
        {
            const int qq = q < H ? q : N - q;
            float w = 0.0f;
            if (qq < lifter) w = 1.0f;
            else if (qq < lifter + 4) w = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (qq - lifter) / 4.0f);
            cep[(size_t) q] *= w;
        }
        fft->perform (cep.data(), spec.data(), true);
        std::swap (cep, spec);
        const float invScale = inverseScale();
        for (int k = 0; k < H; ++k) env[(size_t) k] = std::exp (cep[(size_t) k].real() * invScale);

        // desloca a excitacao (harmonicas sem o envelope)
        std::fill (synMag.begin(), synMag.end(), 0.0f);
        std::fill (synFreq.begin(), synFreq.end(), 0.0f);
        for (int k = 0; k < H; ++k)
        {
            const int j = (int) std::lround ((float) k * ratio);
            if (j >= H) break;
            const float e = mag[(size_t) k] / (env[(size_t) k] + 1.0e-9f);
            if (e > synMag[(size_t) j]) synFreq[(size_t) j] = freq[(size_t) k] * ratio;   // a harmonica mais forte define a fase
            synMag[(size_t) j] += e;
        }

        // reaplica o envelope (deslocado pelo formante) e sintetiza
        for (int j = 0; j < H; ++j)
        {
            const float src = (float) j / fRatio;
            float e;
            if (src >= (float) (H - 1)) e = env[(size_t) (H - 1)] * 0.1f;
            else { const int a = (int) src; const float f = src - (float) a; e = env[(size_t) a] * (1.0f - f) + env[(size_t) a + 1] * f; }
            const float m = synMag[(size_t) j] * e;
            sumPhase[(size_t) j] += pi2 * synFreq[(size_t) j] / (float) osamp;
            sumPhase[(size_t) j] -= pi2 * std::floor (sumPhase[(size_t) j] / pi2);
            buf[(size_t) j] = std::polar (m, sumPhase[(size_t) j]);
        }
        for (int j = H; j < N; ++j) buf[(size_t) j] = std::conj (buf[(size_t) (N - j)]);
        fft->perform (buf.data(), spec.data(), true);
        std::swap (buf, spec);

        const float g = olaGain * invScale;
        for (int k = 0; k < N; ++k) outAcc[(size_t) k] += buf[(size_t) k].real() * win[(size_t) k] * g;
        for (int k = 0; k < hop; ++k) outFifo[(size_t) k] = outAcc[(size_t) k];
        std::move (outAcc.begin() + hop, outAcc.begin() + hop + N, outAcc.begin());
        std::fill (outAcc.begin() + N, outAcc.end(), 0.0f);
        std::move (inFifo.begin() + hop, inFifo.end(), inFifo.begin());
    }

    // a FFT inversa do JUCE nao normaliza em todas as versoes: mede uma vez
    float inverseScale()
    {
        if (invScaleCached > 0.0f) return invScaleCached;
        std::vector<std::complex<float>> t ((size_t) N, { 0.0f, 0.0f });
        t[0] = { 1.0f, 0.0f };
        std::vector<std::complex<float>> u ((size_t) N);
        fft->perform (t.data(), u.data(), false);
        fft->perform (u.data(), t.data(), true);
        invScaleCached = 1.0f / std::max (1.0e-9f, t[0].real());
        return invScaleCached;
    }

    static constexpr int osamp = 8;
    double sr = 48000.0;
    int order = 11, N = 2048, hop = 256, rover = 0, lifter = 64;
    float olaGain = 1.0f, invScaleCached = -1.0f;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> win, lastPhase, sumPhase, mag, freq, env, synMag, synFreq, inFifo, outAcc, outFifo;
    std::vector<std::complex<float>> buf, cep, spec;
};

} // namespace amu
