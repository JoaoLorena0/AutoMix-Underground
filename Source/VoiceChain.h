#pragma once
// Cadeia interna do modo VOZ (depois da afinacao, que e o Auto-Tune Pro hospedado).
// Ordem: passa-alta -> corpo -> lama -> presenca -> ar -> telefone/lo-fi -> de-esser ->
// compressor -> saturacao -> [dobra + eco + reverb em paralelo, abaixando quando a voz canta].

#include "DSP.h"
#include "VoiceBrain.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace amu
{

class VoiceChain
{
public:
    void prepare (double fs, int maxBlock)
    {
        sr = fs;
        for (auto* b : { &hp1, &hp2, &body, &mud, &pres, &air, &telHp, &telLp, &lofiLp, &sendHp, &sendLp, &dlyHp, &dlyLp })
            b->reset();
        deessSplit.reset();
        comp.prepare (fs);
        envFull.prepare (fs, 1.0f, 60.0f);
        envHi.prepare (fs, 0.5f, 40.0f);
        voiceEnv.prepare (fs, 5.0f, 250.0f);
        const int maxDly = (int) (fs * 2.1);
        for (int c = 0; c < 2; ++c) { dly[c].assign ((size_t) maxDly, 0.0f); dbl[c].assign ((size_t) (fs * 0.05) + 4, 0.0f); pre[c].assign ((size_t) (fs * 0.08) + 4, 0.0f); }
        dPos = 0; dbPos = 0; prePos = 0; lfo = 0.0;
        reverb.reset();
        revBuf.setSize (2, std::max (1, maxBlock));
        set (settings, 120.0, 1.0f);
    }

    void set (const VoiceSettings& v, double bpm, float amount)
    {
        settings = v;
        amt = amount;
        hp1.highPass (sr, v.hpf, 0.5412); hp2.highPass (sr, v.hpf, 1.3066);
        body.lowShelf (sr, 180.0, v.body * amt);
        mud.peak (sr, 300.0, 1.2, v.mud * amt);
        pres.peak (sr, 3500.0, 0.9, v.presence * amt);
        air.highShelf (sr, 10000.0, v.air * amt);
        tel = v.telephone * amt;
        telHp.highPass (sr, 450.0, 0.9); telLp.lowPass (sr, 3200.0, 0.9);
        lofiLp.lowPass (sr, 9000.0 - 6000.0 * v.lofi * amt);
        deessSplit.setup (sr, 6000.0);
        comp.set (-24.0f + 8.0f * (1.0f - v.comp), 1.5f + 4.5f * v.comp * amt, 4.0f, 90.0f);
        satMix = v.sat * amt;
        // efeitos
        const double beats = bpm > 40.0 ? bpm : 120.0;
        dlySamples = juce::jlimit (1, (int) dly[0].size() - 2, (int) (60.0 / beats * v.delayBeats * sr));
        dlyFb = 0.25f + 0.2f * v.delay;
        dlyMix = v.delay * 0.55f * amt;
        dlyHp.highPass (sr, 350.0); dlyLp.lowPass (sr, 4500.0);
        dblMix = v.width * 0.5f * amt;
        revMix = v.reverb * 0.9f * amt;
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.3f + 0.68f * v.room;
        rp.damping = 0.45f;
        rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f;
        reverb.setParameters (rp);
        preSamples = (int) ((0.015 + 0.04 * v.room) * sr);
        sendHp.highPass (sr, 300.0); sendLp.lowPass (sr, 7500.0);
    }

    float deessDb = 0.0f;   // para a interface

    void process (float* L, float* R, int n)
    {
        const bool stereo = R != nullptr;
        float maxDe = 0.0f;
        if (revBuf.getNumSamples() < n) revBuf.setSize (2, n, false, false, true);
        float* rl = revBuf.getWritePointer (0);
        float* rr = revBuf.getWritePointer (1);

        for (int i = 0; i < n; ++i)
        {
            float x[2] = { L[i], stereo ? R[i] : L[i] };
            const int nch = stereo ? 2 : 1;
            for (int c = 0; c < nch; ++c)
            {
                float y = hp2.process (hp1.process (x[c], c), c);
                y = body.process (y, c); y = mud.process (y, c); y = pres.process (y, c); y = air.process (y, c);
                if (tel > 0.0f)
                {
                    const float t = std::tanh (3.0f * telLp.process (telHp.process (y, c), c)) * 0.6f;
                    y = y + tel * (t - y);
                }
                if (settings.lofi > 0.0f) y = lofiLp.process (y, c);
                x[c] = y;
            }
            if (! stereo) x[1] = x[0];

            // de-esser: segura a banda acima de 6 kHz quando ela salta em relacao a voz toda
            if (settings.deess > 0.0f)
            {
                float lo[2], hi[2];
                for (int c = 0; c < nch; ++c) deessSplit.split (x[c], c, lo[c], hi[c]);
                if (! stereo) { lo[1] = lo[0]; hi[1] = hi[0]; }
                const float ef = envFull.process (std::max (std::fabs (x[0]), std::fabs (x[1])));
                const float eh = envHi.process (std::max (std::fabs (hi[0]), std::fabs (hi[1])));
                const float over = gainToDb (eh + 1e-9f) - gainToDb (ef + 1e-9f) + 9.0f + 6.0f * (1.0f - settings.deess);
                const float red = over > 0.0f ? std::min (12.0f, over * 0.75f * amt) : 0.0f;
                maxDe = std::max (maxDe, red);
                const float g = dbToGain (-red);
                x[0] = lo[0] + hi[0] * g; x[1] = lo[1] + hi[1] * g;
            }

            const float cg = comp.gainFor (std::max (std::fabs (x[0]), std::fabs (x[1])));
            x[0] *= cg; x[1] *= cg;
            if (satMix > 0.0f)
                for (float& y : x) y += satMix * (std::tanh (2.5f * y) / 2.5f - y) * 2.0f;

            // atividade da voz (para abaixar os efeitos enquanto canta)
            const float ve = voiceEnv.process (std::fabs (0.5f * (x[0] + x[1])));
            peakVe = std::max (ve, peakVe * 0.99999f);
            const float act = peakVe > 1e-5f ? juce::jlimit (0.0f, 1.0f, ve / peakVe) : 0.0f;
            const float duck = 1.0f - 0.6f * act;

            const float mono = 0.5f * (x[0] + x[1]);
            float outL = x[0], outR = x[1];

            // dobra: duas copias curtas moduladas, uma em cada lado
            if (dblMix > 0.0f)
            {
                const int N = (int) dbl[0].size();
                dbl[0][(size_t) dbPos] = mono;
                lfo += 2.0 * kPi * 0.35 / sr;
                const float dl = (float) ((0.012 + 0.003 * std::sin (lfo)) * sr);
                const float dr = (float) ((0.017 + 0.003 * std::sin (lfo * 1.3 + 1.0)) * sr);
                outL += dblMix * readFrac (dbl[0], dbPos, dl, N);
                outR += dblMix * readFrac (dbl[0], dbPos, dr, N);
                dbPos = (dbPos + 1) % N;
            }

            // eco com realimentacao, filtrado, pingue-pongue
            if (dlyMix > 0.0f)
            {
                const int N = (int) dly[0].size();
                const int rp = (dPos - dlySamples + N) % N;
                const float yl = dly[0][(size_t) rp], yr = dly[1][(size_t) rp];
                const float in = dlyLp.process (dlyHp.process (mono, 0), 0);
                dly[0][(size_t) dPos] = in + dlyFb * yr;
                dly[1][(size_t) dPos] = dlyFb * yl;
                outL += dlyMix * duck * yl; outR += dlyMix * duck * yr;
                dPos = (dPos + 1) % N;
            }

            // envio para o reverb (com pre-delay e filtros); processado em bloco abaixo
            {
                const int N = (int) pre[0].size();
                pre[0][(size_t) prePos] = sendLp.process (sendHp.process (mono, 0), 0);
                const float s = pre[0][(size_t) ((prePos - preSamples + N) % N)];
                prePos = (prePos + 1) % N;
                rl[i] = s * revMix * duck; rr[i] = rl[i];
            }

            L[i] = outL;
            if (stereo) R[i] = outR;
        }

        if (revMix > 0.0f)
        {
            reverb.processStereo (rl, rr, n);
            for (int i = 0; i < n; ++i) { L[i] += rl[i]; if (stereo) R[i] += rr[i]; else L[i] += rr[i] * 0.0f; }
        }
        deessDb = maxDe;
    }

private:
    static float readFrac (const std::vector<float>& b, int pos, float d, int N)
    {
        float rp = (float) pos - d;
        while (rp < 0) rp += (float) N;
        const int i0 = (int) rp, i1 = (i0 + 1) % N;
        const float f = rp - (float) i0;
        return b[(size_t) i0] * (1.0f - f) + b[(size_t) i1] * f;
    }

    double sr = 48000.0, lfo = 0.0;
    VoiceSettings settings;
    float amt = 1.0f, tel = 0.0f, satMix = 0.0f, dlyFb = 0.3f, dlyMix = 0.0f, dblMix = 0.0f, revMix = 0.0f, peakVe = 0.0f;
    int dlySamples = 1000, preSamples = 1000, dPos = 0, dbPos = 0, prePos = 0;
    Biquad hp1, hp2, body, mud, pres, air, telHp, telLp, lofiLp, sendHp, sendLp, dlyHp, dlyLp;
    LR4 deessSplit;
    Compressor comp;
    Envelope envFull, envHi, voiceEnv;
    std::vector<float> dly[2], dbl[2], pre[2];
    juce::Reverb reverb;
    juce::AudioBuffer<float> revBuf;
};

} // namespace amu
