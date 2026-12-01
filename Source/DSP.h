#pragma once
// Blocos de DSP sem alocacao no audio thread.

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <memory>
#include <juce_dsp/juce_dsp.h>

namespace amu
{

constexpr double kPi = 3.14159265358979323846;

inline float dbToGain (float db)  { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)   { return g > 1.0e-9f ? 20.0f * std::log10 (g) : -180.0f; }

// ------------------------------------------------------------------ Biquad
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }
    void setIdentity() { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    inline float process (float x, int ch)
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }

    void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
    {
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }

    void lowPass (double fs, double f, double q = 0.70710678)
    {
        f = std::min (f, fs * 0.45);
        const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highPass (double fs, double f, double q = 0.70710678)
    {
        f = std::min (f, fs * 0.45);
        const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double fs, double f, double q, double gainDb)
    {
        f = std::min (f, fs * 0.45);
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * f / fs;
        const double c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double fs, double f, double gainDb, double q = 0.70710678)
    {
        f = std::min (f, fs * 0.45);
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * f / fs;
        const double c = std::cos (w), s = std::sin (w), al = s / (2 * q), sa = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
             (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
    }
    void highShelf (double fs, double f, double gainDb, double q = 0.70710678)
    {
        f = std::min (f, fs * 0.45);
        const double A = std::pow (10.0, gainDb / 40.0), w = 2 * kPi * f / fs;
        const double c = std::cos (w), s = std::sin (w), al = s / (2 * q), sa = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
             (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
    }
};

// Linkwitz-Riley 4a ordem (dois Butterworth em serie): low + high = allpass
struct LR4
{
    Biquad lp1, lp2, hp1, hp2;
    void setup (double fs, double f) { lp1.lowPass (fs, f); lp2.lowPass (fs, f); hp1.highPass (fs, f); hp2.highPass (fs, f); }
    void reset() { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
    inline void split (float x, int ch, float& lo, float& hi)
    {
        lo = lp2.process (lp1.process (x, ch), ch);
        hi = hp2.process (hp1.process (x, ch), ch);
    }
};

// ------------------------------------------------------------------ Loudness (ITU-R BS.1770)
class LoudnessMeter
{
public:
    void prepare (double fs)
    {
        // Pre-filtro (shelf) e RLB, formulas da libebur128
        double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        double K = std::tan (kPi * f0 / fs);
        double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        double a0 = 1.0 + K / Q + K * K;
        pre.b0 = (Vh + Vb * K / Q + K * K) / a0; pre.b1 = 2.0 * (K * K - Vh) / a0;
        pre.b2 = (Vh - Vb * K / Q + K * K) / a0; pre.a1 = 2.0 * (K * K - 1.0) / a0;
        pre.a2 = (1.0 - K / Q + K * K) / a0;

        f0 = 38.13547087602444; Q = 0.5003270373238773; K = std::tan (kPi * f0 / fs);
        double d = 1.0 + K / Q + K * K;
        rlb.b0 = 1.0; rlb.b1 = -2.0; rlb.b2 = 1.0;
        rlb.a1 = 2.0 * (K * K - 1.0) / d; rlb.a2 = (1.0 - K / Q + K * K) / d;

        subLen = std::max (1, (int) std::lround (fs * 0.1));
        blocks.clear();
        blocks.reserve (40000);   // ~66 min de blocos de 100 ms
        resetAll();
    }

    void resetAll()
    {
        pre.reset(); rlb.reset();
        subAcc = 0; subCount = 0; ringPos = 0; ringFill = 0;
        ring.fill (0.0);
        blocks.clear();
        momentaryE = shortE = 0;
    }

    void resetIntegrated() { blocks.clear(); }
    void setCollect (bool c) { collect = c; }

    inline void push (float l, float r, bool stereo)
    {
        const float kl = rlb.process (pre.process (l, 0), 0);
        double e = (double) kl * kl;
        if (stereo)
        {
            const float kr = rlb.process (pre.process (r, 1), 1);
            e += (double) kr * kr;
        }
        subAcc += e;
        if (++subCount >= subLen) closeSub();
    }

    static double energyToLufs (double e) { return e > 1.0e-15 ? -0.691 + 10.0 * std::log10 (e) : -150.0; }

    double momentaryLufs() const { return energyToLufs (momentaryE); }
    double shortTermLufs() const { return energyToLufs (shortE); }
    size_t numBlocks() const      { return blocks.size(); }

    // loudness integrada com gating absoluto -70 e relativo -10 LU
    double integratedLufs (double relGate = -10.0) const
    {
        const double absE = std::pow (10.0, (-70.0 + 0.691) / 10.0);
        double sum = 0; size_t n = 0;
        for (double b : blocks) if (b > absE) { sum += b; ++n; }
        if (n == 0) return -150.0;
        const double relE = (sum / (double) n) * std::pow (10.0, relGate / 10.0);
        sum = 0; n = 0;
        for (double b : blocks) if (b > absE && b > relE) { sum += b; ++n; }
        return n ? energyToLufs (sum / (double) n) : -150.0;
    }

    // quantos blocos de 400 ms passaram do gate absoluto (tempo "ativo" x 0.1 s)
    size_t activeBlocks() const
    {
        const double absE = std::pow (10.0, (-60.0 + 0.691) / 10.0);
        size_t n = 0;
        for (double b : blocks) if (b > absE) ++n;
        return n;
    }

private:
    void closeSub()
    {
        ring[(size_t) ringPos] = subAcc / (double) subLen;
        ringPos = (ringPos + 1) % 30;
        ringFill = std::min (ringFill + 1, 30);
        subAcc = 0; subCount = 0;

        double m = 0; for (int i = 1; i <= 4; ++i) m += ring[(size_t) ((ringPos - i + 30) % 30)];
        momentaryE = ringFill >= 4 ? m / 4.0 : 0.0;
        double s = 0; for (int i = 0; i < ringFill; ++i) s += ring[(size_t) i];
        shortE = ringFill > 0 ? s / ringFill : 0.0;

        if (collect && ringFill >= 4 && blocks.size() < blocks.capacity())
            blocks.push_back (momentaryE);
    }

    Biquad pre, rlb;
    int subLen = 4800, subCount = 0, ringPos = 0, ringFill = 0;
    double subAcc = 0, momentaryE = 0, shortE = 0;
    std::array<double, 30> ring {};
    std::vector<double> blocks;
    bool collect = false;
};

// ------------------------------------------------------------------ Compressor
class Compressor
{
public:
    void prepare (double fs) { sr = fs; env = -120; }
    void set (float thrDb, float ratio, float atkMs, float relMs, float kneeDb = 6.0f)
    {
        thr = thrDb; rat = std::max (1.0f, ratio); knee = kneeDb;
        atk = (float) std::exp (-1.0 / (0.001 * std::max (0.1f, atkMs) * sr));
        rel = (float) std::exp (-1.0 / (0.001 * std::max (1.0f, relMs) * sr));
    }
    void reset() { env = -120; }

    // retorna ganho linear para a amostra, dado o nivel do detector (linear)
    inline float gainFor (float level)
    {
        const float xdb = gainToDb (level);
        const float c = xdb > env ? atk : rel;
        env = c * env + (1.0f - c) * xdb;
        const float over = env - thr;
        float gr = 0.0f;
        if (rat > 1.0f)
        {
            if (2.0f * over < -knee) gr = 0.0f;
            else if (2.0f * over > knee) gr = over * (1.0f - 1.0f / rat);
            else { const float t = over + knee * 0.5f; gr = (1.0f - 1.0f / rat) * t * t / (2.0f * knee); }
        }
        lastGr = gr;
        return dbToGain (-gr);
    }
    float lastGr = 0;

private:
    double sr = 48000;
    float thr = 0, rat = 1, knee = 6, atk = 0.9f, rel = 0.99f, env = -120;
};

// ------------------------------------------------------------------ Envelope follower
struct Envelope
{
    float a = 0.99f, r = 0.999f, v = 0;
    void prepare (double fs, float atkMs, float relMs)
    {
        a = (float) std::exp (-1.0 / (0.001 * atkMs * fs));
        r = (float) std::exp (-1.0 / (0.001 * relMs * fs));
        v = 0;
    }
    inline float process (float x)
    {
        const float c = x > v ? a : r;
        v = c * v + (1.0f - c) * x;
        return v;
    }
};

// ------------------------------------------------------------------ Clipper suave
inline float softClip (float x, float t)
{
    const float a = std::fabs (x), k = 0.75f * t;
    if (a <= k) return x;
    const float y = k + (t - k) * std::tanh ((a - k) / (t - k));
    return std::copysign (y, x);
}

// ------------------------------------------------------------------ Limiter com lookahead
// Minimo deslizante + media movel na mesma janela: garante que o ganho ja
// chegou ao valor necessario quando o pico sai da linha de atraso.
class LookaheadLimiter
{
public:
    // extraDelay: atraso adicional do audio (para alinhar com uma deteccao que chega atrasada)
    void prepare (double fs, int numCh, float lookaheadMs, float releaseMs, int extraDelay = 0)
    {
        L = std::max (1, (int) std::lround (fs * lookaheadMs * 0.001));
        D = L + std::max (0, extraDelay);
        chans = numCh;
        delay.assign ((size_t) (numCh * D), 0.0f);
        dq.assign ((size_t) (L + 2), 0);
        rel = (float) std::exp (-1.0 / (0.001 * releaseMs * fs));
        reset();
    }
    void reset()
    {
        std::fill (delay.begin(), delay.end(), 0.0f);
        pos = 0; apos = 0; envRel = 1.0f; boxSum = (double) L; head = tail = 0; idx = 0;
        boxBuf.assign ((size_t) L, 1.0f);
        minVals.assign ((size_t) (L + 2), 1.0f);
    }
    void setCeiling (float lin) { ceil = lin; }
    int latency() const { return D; }

    // processa um frame; o pico e medido no proprio frame
    inline void process (float* frame)
    {
        float peak = 0;
        for (int c = 0; c < chans; ++c) peak = std::max (peak, std::fabs (frame[c]));
        processWithPeak (frame, peak);
    }

    // processa um frame usando um pico externo (ex.: true peak medido com oversampling)
    inline void processWithPeak (float* frame, float peak)
    {
        const float need = peak > ceil ? ceil / peak : 1.0f;

        // minimo deslizante (deque monotona) sobre as ultimas L+1 amostras de "need"
        const long n = idx++;
        while (head != tail && minVals[(size_t) ((tail - 1 + (L + 2)) % (L + 2))] >= need)
            tail = (tail - 1 + (L + 2)) % (L + 2);
        minVals[(size_t) tail] = need; dq[(size_t) tail] = n; tail = (tail + 1) % (L + 2);
        while (dq[(size_t) head] <= n - L - 1) head = (head + 1) % (L + 2);
        const float wmin = minVals[(size_t) head];

        // release suave (ataque instantaneo no minimo)
        envRel = std::min (wmin, envRel * rel + (1.0f - rel) * wmin);
        envRel = std::min (envRel, 1.0f);

        // media movel de L amostras
        boxSum += envRel - boxBuf[(size_t) pos];
        boxBuf[(size_t) pos] = envRel;
        float g = (float) (boxSum / (double) L);
        g = std::min (g, 1.0f);
        pos = (pos + 1) % L;

        for (int c = 0; c < chans; ++c)
        {
            float& d = delay[(size_t) (c * D + apos)];
            const float out = d * g;
            d = frame[c];
            frame[c] = out;
        }
        apos = (apos + 1) % D;
        lastGain = g;
    }
    float lastGain = 1.0f;

private:
    int L = 64, D = 64, chans = 2, pos = 0, apos = 0, head = 0, tail = 0;
    long idx = 0;
    float rel = 0.999f, envRel = 1.0f, ceil = 0.89f;
    double boxSum = 64;
    std::vector<float> delay, boxBuf, minVals;
    std::vector<long> dq;
};

// ------------------------------------------------------------------ Espectro medio em 1/6 de oitava
class SpectrumLearner
{
public:
    static constexpr int order = 12, size = 1 << order, hop = size / 2;
    static constexpr int numBands = 60;              // 20 Hz * 2^(k/6)

    static float bandFreq (int k) { return 20.0f * std::pow (2.0f, (float) k / 6.0f); }

    void prepare (double fs)
    {
        sr = fs;
        fifo.assign ((size_t) size, 0.0f);
        window.resize ((size_t) size);
        for (int i = 0; i < size; ++i)
            window[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * kPi * i / (size - 1));
        binBand.resize ((size_t) size / 2);
        binChroma.resize ((size_t) size / 2);
        for (int b = 0; b < size / 2; ++b)
        {
            const double f = (double) b * fs / size;
            int k = f < 20.0 ? -1 : (int) std::floor (6.0 * std::log2 (f / 20.0) + 0.5);
            binBand[(size_t) b] = (k >= 0 && k < numBands) ? k : -1;
            int pc = -1;
            if (f >= 80.0 && f <= 1200.0)
            {
                const int midi = (int) std::lround (69.0 + 12.0 * std::log2 (f / 440.0));
                pc = ((midi % 12) + 12) % 12;
            }
            binChroma[(size_t) b] = pc;
        }
        reset();
    }
    void reset() { fill = 0; frames = 0; std::fill (power.begin(), power.end(), 0.0); chroma.fill (0.0); std::fill (fifo.begin(), fifo.end(), 0.0f); }

    // retorna true quando um quadro esta pronto em 'frame' (para FFT externa)
    inline bool push (float x)
    {
        fifo[(size_t) fill++] = x;
        if (fill < size) return false;
        fill = hop;
        return true;
    }
    // copia janela para o buffer de FFT (tamanho 2*size) e desloca fifo
    void takeFrame (float* fftData)
    {
        double ms = 0;
        for (int i = 0; i < size; ++i) { fftData[i] = fifo[(size_t) i] * window[(size_t) i]; ms += (double) fifo[(size_t) i] * fifo[(size_t) i]; }
        for (int i = size; i < 2 * size; ++i) fftData[i] = 0.0f;
        std::copy (fifo.begin() + hop, fifo.end(), fifo.begin());
        lastFrameRms = (float) std::sqrt (ms / size);
    }
    void accumulate (const float* magnitudes)
    {
        if (lastFrameRms < 0.001f) return;   // ignora silencio (< -60 dBFS)
        for (int b = 1; b < size / 2; ++b)
        {
            const int k = binBand[(size_t) b];
            if (k >= 0) power[(size_t) k] += (double) magnitudes[b] * magnitudes[b];
            const int pc = binChroma[(size_t) b];
            if (pc >= 0) chroma[(size_t) pc] += (double) magnitudes[b] * magnitudes[b];
        }
        ++frames;
    }
    std::array<double, 12> chroma {};   // energia por nota (C..B), 80-1200 Hz

    int frames = 0;
    std::array<double, numBands> power {};
    float lastFrameRms = 0;

    // espectro medio em dB por banda
    void bandsDb (std::array<float, numBands>& out) const
    {
        for (int k = 0; k < numBands; ++k)
            out[(size_t) k] = frames > 0 && power[(size_t) k] > 0 ? (float) (10.0 * std::log10 (power[(size_t) k] / frames)) : -150.0f;
    }

private:
    double sr = 48000;
    int fill = 0;
    std::vector<float> fifo, window;
    std::vector<int> binBand, binChroma;
};



// ------------------------------------------------------------------ Multibanda automatico (master)
// 3 bandas (Linkwitz-Riley). Cada banda tem limiar automatico: compara o nivel curto
// com a propria media longa (~3 s), entao so segura o que sobe acima do "normal" da banda.
class MultibandAuto
{
public:
    struct Band { float ratio = 1, offsetDb = 3, atkMs = 10, relMs = 100; };

    void prepare (double fs) { sr = fs; for (auto& b : st) b = {}; x1.reset(); x2.reset(); ap.reset(); setSplits (120.0f, 2500.0f); }
    void setSplits (float f1, float f2) { x1.setup (sr, f1); x2.setup (sr, f2); ap.setup (sr, f2); }
    void setBand (int i, Band b)
    {
        bands[i] = b;
        auto& s = st[i];
        s.aDet = (float) std::exp (-1.0 / (0.010 * sr));
        s.aLong = (float) std::exp (-1.0 / (3.0 * sr));
        s.aAtk = (float) std::exp (-1.0 / (0.001 * b.atkMs * sr));
        s.aRel = (float) std::exp (-1.0 / (0.001 * b.relMs * sr));
    }
    float grDb[3] {};

    inline void process (float& l, float& r, bool stereo)
    {
        float lo[2], mid[2], hi[2], rest[2];
        const float in[2] = { l, r };
        const int nch = stereo ? 2 : 1;
        for (int c = 0; c < nch; ++c)
        {
            x1.split (in[c], c, lo[c], rest[c]);
            x2.split (rest[c], c, mid[c], hi[c]);
            // compensa a fase do corte de cima na banda grave
            float a, b; ap.split (lo[c], c, a, b); lo[c] = a + b;
        }
        if (! stereo) { lo[1] = lo[0]; mid[1] = mid[0]; hi[1] = hi[0]; }
        float* bandsPtr[3] = { lo, mid, hi };
        for (int i = 0; i < 3; ++i)
        {
            auto& s = st[i];
            const float e = 0.5f * (bandsPtr[i][0] * bandsPtr[i][0] + bandsPtr[i][1] * bandsPtr[i][1]);
            s.det = s.aDet * s.det + (1 - s.aDet) * e;
            s.lng = s.aLong * s.lng + (1 - s.aLong) * e;
            const float over = 10.0f * std::log10 ((s.det + 1e-12f) / (s.lng + 1e-12f)) - bands[i].offsetDb;
            const float target = over > 0 ? over * (1.0f - 1.0f / std::max (1.0f, bands[i].ratio)) : 0.0f;
            s.gr = target > s.gr ? s.aAtk * s.gr + (1 - s.aAtk) * target : s.aRel * s.gr + (1 - s.aRel) * target;
            grDb[i] = s.gr;
            const float g = dbToGain (-s.gr);
            bandsPtr[i][0] *= g; bandsPtr[i][1] *= g;
        }
        l = lo[0] + mid[0] + hi[0];
        r = lo[1] + mid[1] + hi[1];
    }

private:
    struct State { float det = 0, lng = 0, gr = 0, aDet = 0.99f, aLong = 0.9999f, aAtk = 0.99f, aRel = 0.999f; };
    double sr = 48000;
    Band bands[3];
    State st[3];
    LR4 x1, x2, ap;
};

// ------------------------------------------------------------------ EQ inteligente (estilo soothe)
// STFT com overlap-add. A cada quadro compara cada faixa de frequencia com a media do
// espectro em volta (1/3 de oitava) e corta so o que salta acima dela: ressonancias e
// agudos asperos, so na hora em que aparecem. Os ganhos sao iguais nos dois canais
// (nao mexe na imagem estereo). Latencia = N amostras.
class SpectralTamer
{
public:
    static constexpr int order = 10, N = 1 << order, hop = N / 4, bins = N / 2 + 1;

    void prepare (double fs, int numCh)
    {
        sr = fs; chans = std::max (1, std::min (2, numCh));
        fft = std::make_unique<juce::dsp::FFT> (order);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * (float) kPi * (float) i / (float) N);
        for (int c = 0; c < 2; ++c)
        {
            in[c].assign ((size_t) N, 0.0f);
            out[c].assign ((size_t) (2 * N), 0.0f);
            buf[c].assign ((size_t) (2 * N), 0.0f);
        }
        logm.assign ((size_t) bins, 0.0f); pre.assign ((size_t) bins + 1, 0.0); pw.assign ((size_t) bins, 0.0f);
        pwA = (float) std::exp (-(hop / fs) / 0.05);
        gain.assign ((size_t) bins, 1.0f);
        inPos = 0; outPos = 0; count = 0;
        const double hopSec = hop / fs;
        atk = (float) std::exp (-hopSec / 0.004);
        rel = (float) std::exp (-hopSec / 0.08);
        setRange (200.0f, 12000.0f);
    }

    void setRange (float lo, float hi)
    {
        kLo = std::max (1, (int) (lo * N / sr));
        kHi = std::min (bins - 2, (int) (hi * N / sr));
    }
    void setDepth (float d) { depth = juce::jlimit (0.0f, 1.0f, d); }
    int latency() const { return N; }
    float lastReductionDb = 0.0f;

    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            in[0][(size_t) inPos] = L[i];
            if (chans > 1) in[1][(size_t) inPos] = R != nullptr ? R[i] : L[i];
            inPos = (inPos + 1) % N;

            L[i] = out[0][(size_t) outPos];
            out[0][(size_t) outPos] = 0.0f;
            if (chans > 1 && R != nullptr) { R[i] = out[1][(size_t) outPos]; out[1][(size_t) outPos] = 0.0f; }
            outPos = (outPos + 1) % (2 * N);

            if (++count >= hop) { count = 0; frame(); }
        }
    }

private:
    void frame()
    {
        for (int c = 0; c < chans; ++c)
        {
            auto& b = buf[c];
            for (int i = 0; i < N; ++i) b[(size_t) i] = in[c][(size_t) ((inPos + i) % N)] * win[(size_t) i];
            std::fill (b.begin() + N, b.end(), 0.0f);
            fft->performRealOnlyForwardTransform (b.data());
        }
        // potencia combinada, suavizada no tempo (~30 ms) para nao reagir ao "chiado" de cada quadro
        for (int k = 0; k < bins; ++k)
        {
            float e = 0.0f;
            for (int c = 0; c < chans; ++c) { const float re = buf[c][(size_t) (2 * k)], im = buf[c][(size_t) (2 * k + 1)]; e += re * re + im * im; }
            pw[(size_t) k] = pwA * pw[(size_t) k] + (1.0f - pwA) * e;
            logm[(size_t) k] = 10.0f * std::log10 (pw[(size_t) k] + 1.0e-20f);
        }
        pre[0] = 0.0;
        for (int k = 0; k < bins; ++k) pre[(size_t) k + 1] = pre[(size_t) k] + pw[(size_t) k];

        float redSum = 0.0f; int redN = 0;
        for (int k = 0; k < bins; ++k)
        {
            float target = 1.0f;
            if (depth > 0.0f && k >= kLo && k <= kHi && logm[(size_t) k] > -120.0f)
            {
                const int w = std::max (5, (int) (k * 0.12f));         // ~1/3 de oitava
                const int a = std::max (0, k - w), b = std::min (bins - 1, k + w);
                // media em volta SEM o centro (+-2 bins), para o proprio pico nao puxar a referencia
                const int ca = std::max (a, k - 2), cb = std::min (b, k + 2);
                const double tot = (pre[(size_t) b + 1] - pre[(size_t) a]) - (pre[(size_t) cb + 1] - pre[(size_t) ca]);
                const int cnt = (b - a + 1) - (cb - ca + 1);
                const double meanPw = cnt > 0 ? tot / (double) cnt : pw[(size_t) k];
                const float excess = logm[(size_t) k] - 10.0f * (float) std::log10 (meanPw + 1.0e-20);
                const float red = std::min (12.0f * depth + 2.0f, std::max (0.0f, (excess - 6.0f) * (0.35f + 0.65f * depth)));
                target = dbToGain (-red);
                redSum += red; ++redN;
            }
            float& g = gain[(size_t) k];
            g = target < g ? atk * g + (1.0f - atk) * target : rel * g + (1.0f - rel) * target;
        }
        lastReductionDb = redN > 0 ? redSum / (float) redN : 0.0f;

        for (int c = 0; c < chans; ++c)
        {
            auto& b = buf[c];
            for (int k = 0; k < bins; ++k) { b[(size_t) (2 * k)] *= gain[(size_t) k]; b[(size_t) (2 * k + 1)] *= gain[(size_t) k]; }
            for (int k = 1; k < N / 2; ++k)
            {   // espelho conjugado
                b[(size_t) (2 * (N - k))] = b[(size_t) (2 * k)];
                b[(size_t) (2 * (N - k) + 1)] = -b[(size_t) (2 * k + 1)];
            }
            fft->performRealOnlyInverseTransform (b.data());
            // Hann na analise e na sintese com hop N/4: soma = 1.5
            for (int i = 0; i < N; ++i)
                out[c][(size_t) ((outPos + i) % (2 * N))] += b[(size_t) i] * win[(size_t) i] * (1.0f / 1.5f);
        }
    }

    double sr = 48000;
    int chans = 2, inPos = 0, outPos = 0, count = 0, kLo = 4, kHi = 250;
    float depth = 0.0f, atk = 0.5f, rel = 0.9f, pwA = 0.8f;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> win, logm, gain, pw;
    std::vector<double> pre;
    std::vector<float> in[2], out[2], buf[2];
};

} // namespace amu
