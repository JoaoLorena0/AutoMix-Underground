#pragma once
// Blocos de DSP sem alocacao no audio thread.

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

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
        for (int b = 0; b < size / 2; ++b)
        {
            const double f = (double) b * fs / size;
            int k = f < 20.0 ? -1 : (int) std::floor (6.0 * std::log2 (f / 20.0) + 0.5);
            binBand[(size_t) b] = (k >= 0 && k < numBands) ? k : -1;
        }
        reset();
    }
    void reset() { fill = 0; frames = 0; std::fill (power.begin(), power.end(), 0.0); std::fill (fifo.begin(), fifo.end(), 0.0f); }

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
        }
        ++frames;
    }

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
    std::vector<int> binBand;
};

} // namespace amu
