// Testes offline do AutoMix Underground.
// Gera uma "musica" sintetica (kick, baixo, hats, vocal, pad), roda varias instancias
// do plugin como se fossem canais do mixer + uma instancia Master, e confere os resultados.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_events/juce_events.h>
#include "PluginProcessor.h"
#include <cstdio>
#include <random>

using namespace amu;

static int failures = 0;
#define CHECK(cond, ...) do { if (cond) { std::printf ("  [ok]   "); } else { std::printf ("  [FAIL] "); ++failures; } std::printf (__VA_ARGS__); std::printf ("\n"); } while (0)

constexpr double FS = 48000.0;
constexpr int BLOCK = 512;
constexpr double BEAT = 60.0 / 128.0;

struct Synth
{
    std::mt19937 rng { 1234 };
    std::uniform_real_distribution<float> uni { -1.0f, 1.0f };
    double t = 0;
    double kickPhase = 0, bassPhase = 0, bassPhaseR = 0, vPhase = 0, resPhase = 0, rumblePhase = 0;
    double padPh[4] {};
    float hp = 0, hpPrev = 0;

    float kick (double tt)
    {
        const double tb = std::fmod (tt, BEAT);
        if (tb < 1.0 / FS) kickPhase = 0;
        const double f = 50.0 + 100.0 * std::exp (-tb / 0.03);
        kickPhase += 2 * kPi * f / FS;
        return (float) (0.9 * std::exp (-tb / 0.25) * std::sin (kickPhase));
    }
    void bass (float& l, float& r)
    {
        bassPhase += 2 * kPi * 55.0 / FS; bassPhaseR += 2 * kPi * 55.4 / FS;
        double a = 0, b = 0;
        for (int k = 1; k <= 6; ++k) { a += std::sin (k * bassPhase) / k; b += std::sin (k * bassPhaseR) / k; }
        l = (float) (0.25 * a); r = (float) (0.25 * b);
    }
    float hats (double tt)
    {
        const double step = BEAT / 4.0, ts = std::fmod (tt, step);
        const float n = uni (rng);
        hp = n - hpPrev; hpPrev = n;                     // ruido "agudo"
        rumblePhase += 2 * kPi * 40.0 / FS;              // ronco de 40 Hz que o HPF deve tirar
        return (float) (0.2 * std::exp (-ts / 0.03) * hp + 0.05 * std::sin (rumblePhase));
    }
    float vocal (double tt)
    {
        const double phrase = std::fmod (tt, 3.0);
        if (phrase > 2.0) return 0.0f;
        const double am = 0.5 + 0.5 * std::sin (2 * kPi * 4.0 * tt);
        const double notes[4] = { 160.0, 180.0, 213.0, 240.0 };
        const double f0 = notes[(int) (tt / 0.5) % 4];
        vPhase += 2 * kPi * f0 / FS;
        resPhase += 2 * kPi * 1000.0 / FS;
        double s = 0;
        for (int k = 1; k <= 20; ++k) { const double f = f0 * k; s += std::sin (k * vPhase) * (1.0 / k) * (f > 300 && f < 3500 ? 2.0 : 0.6); }
        s += 0.8 * std::sin (resPhase);                  // ressonancia forte em 1 kHz
        return (float) (0.12 * am * s);
    }
    void pad (float& l, float& r)
    {
        const double fr[4] = { 220.0, 277.2, 329.6, 2500.0 };
        double a = 0;
        for (int i = 0; i < 4; ++i) { padPh[i] += 2 * kPi * fr[i] / FS; a += std::sin (padPh[i]) * (i == 3 ? 0.5 : 1.0); }
        l = (float) (0.08 * a); r = (float) (0.08 * a * 0.9);
    }
};


// ---- plugin falso para testar o "cerebro" e a cadeia sem precisar dos plugins do usuario
class FakePlugin : public juce::AudioPluginInstance
{
public:
    explicit FakePlugin (float gainDb, bool explode = false, bool compressorParams = false)
        : AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())),
          gain (amu::dbToGain (gainDb)), boom (explode)
    {
        juce::ignoreUnused (compressorParams);
    }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Fake"; d.pluginFormatName = "Fake"; }
    const juce::String getName() const override { return "Fake"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.applyGain (boom ? 100.0f : gain); }
    using AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
private:
    float gain; bool boom;
};

// processador com parametros parecidos com os de um compressor de verdade
class FakeParams : public juce::AudioProcessor
{
public:
    explicit FakeParams (bool withParams)
    {
        if (! withParams) return;
        using namespace juce;
        auto dB = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });
        auto ms = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; });
        auto rt = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + ":1"; });
        addParameter (thr = new AudioParameterFloat (ParameterID { "thr", 1 }, "Threshold", NormalisableRange<float> (-60.0f, 0.0f, 0.0f, 2.0f), -10.0f, dB));
        addParameter (ratio = new AudioParameterFloat (ParameterID { "ratio", 1 }, "Ratio", NormalisableRange<float> (1.0f, 20.0f, 0.0f, 0.4f), 1.0f, rt));
        addParameter (atk = new AudioParameterFloat (ParameterID { "atk", 1 }, "Attack", NormalisableRange<float> (0.1f, 300.0f, 0.0f, 0.3f), 50.0f, ms));
        addParameter (new AudioParameterFloat (ParameterID { "in", 1 }, "Input Gain", NormalisableRange<float> (-24.0f, 24.0f), 0.0f, dB));
    }
    const juce::String getName() const override { return "FakeParams"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    juce::AudioParameterFloat *thr = nullptr, *ratio = nullptr, *atk = nullptr;
};

struct Track
{
    std::unique_ptr<AutoMixProcessor> p;
    juce::AudioBuffer<float> buf { 2, BLOCK };
    LoudnessMeter meter;
};

static void setChoice (AutoMixProcessor& p, const char* id, int index)
{
    auto* prm = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id));
    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) index));
}

static bool finiteBuf (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::printf ("AutoMix Underground - testes\n");

    // ---- teste unitario: deteccao de instrumento pelo nome
    std::printf ("\n[nomes]\n");
    CHECK (roleFromName ("Kick 01") == Role::Kick, "\"Kick 01\" -> Kick");
    CHECK (roleFromName ("808 Glide") == Role::Sub808, "\"808 Glide\" -> 808");
    CHECK (roleFromName ("Voz MC") == Role::Vocal, "\"Voz MC\" -> Vocal");
    CHECK (roleFromName ("HiHat Loop") == Role::Hats, "\"HiHat Loop\" -> Hats");
    CHECK (roleFromName ("Chimbal") == Role::Hats, "\"Chimbal\" -> Hats");
    CHECK (roleFromName ("Backing Vocal") == Role::BackVox, "\"Backing Vocal\" -> Backing Vox");
    CHECK (roleFromName ("Insert 7") == Role::Auto, "\"Insert 7\" -> Auto");

    // ---- teste unitario: limiter nunca passa do teto
    std::printf ("\n[limiter]\n");
    {
        LookaheadLimiter lim; lim.prepare (192000.0, 2, 1.5f, 80.0f); lim.setCeiling (0.8f);
        std::mt19937 rng (7); std::uniform_real_distribution<float> u (-3.0f, 3.0f);
        float mx = 0; float fr[2];
        for (int i = 0; i < 200000; ++i) { fr[0] = u (rng); fr[1] = u (rng) * 0.5f; lim.process (fr); if (i > lim.latency()) mx = std::max ({ mx, std::fabs (fr[0]), std::fabs (fr[1]) }); }
        CHECK (mx <= 0.8001f, "pico maximo %.4f <= teto 0.8", mx);
    }

    // ---- loudness meter: seno 1 kHz a -20 dBFS (pico) mono = -23.0 LUFS (referencia BS.1770 aprox.)
    std::printf ("\n[loudness]\n");
    {
        LoudnessMeter m; m.prepare (FS); m.setCollect (true);
        const float a = dbToGain (-20.0f);
        for (int i = 0; i < (int) FS * 5; ++i) { const float x = a * (float) std::sin (2 * kPi * 997.0 * i / FS); m.push (x, x, true); }
        const double l = m.integratedLufs();
        CHECK (std::fabs (l - (-20.0)) < 0.3, "seno estereo -20 dBFS = %.2f LUFS (esperado ~ -20.0)", l);
    }


    // ---- cerebro: regras e escrita de parametros
    std::printf ("\n[cerebro]\n");
    {
        Analysis a; a.valid = true; a.crest = 12; a.highFrac = 0.05f; a.corr = 0.5f; a.noiseFloorDb = -80;
        auto n808 = decideChain (Role::Sub808, Genre::TrapExp, a);
        CHECK (n808.size() == 1 && n808[0].fn == Fn::Clip, "808 no trap: so clipper externo (harmonicos sao internos, sub limpo)");
        Analysis v = a; v.noiseFloorDb = -50; v.highFrac = 0.005f;
        auto nv = decideChain (Role::Vocal, Genre::Trap, v);
        CHECK (nv.size() == 3 && nv[0].fn == Fn::Denoise && nv[2].fn == Fn::Air, "vocal com chiado e abafado: limpeza -> compressao -> brilho");
        auto nk = decideChain (Role::Kick, Genre::House, a);
        CHECK (nk.empty(), "kick com ataque bom no house: nada extra");
        Analysis dark = a; dark.tilt = -4.0f;
        CHECK (decideMaster (Genre::LoFi, dark, -2.0f).empty(), "lo-fi escuro no master: nao mexe (escuro e o estilo)");
        Analysis trapMix = a; trapMix.tilt = -1.0f; trapMix.highFrac = 0.004f;   // caso real do beat do Joao
        CHECK (decideMaster (Genre::TrapExp, trapMix, tiltTargetBands (genreProfiles[(int) Genre::TrapExp])).empty(),
               "master de trap com 808 pesado e agudos ok: nao poe Fresh Air");
        CHECK (! decideMaster (Genre::TrapExp, dark, tiltTargetBands (genreProfiles[(int) Genre::TrapExp])).empty(), "master bem escuro: poe ar");

        FakeParams fp (true);
        auto book = recipeBook (0.5f, -22.0f);
        const Recipe* comp = nullptr;
        for (auto& rc : book) if (rc.label == "kHs Compressor") comp = &rc;
        juce::String log;
        const bool ok = comp != nullptr && applyRecipe (fp, *comp, log);
        CHECK (ok, "receita do compressor casou com os parametros do plugin");
        CHECK (std::fabs (fp.thr->get() - (-22.0f)) < 0.3f, "threshold = %.2f dB (alvo -22)", fp.thr->get());
        CHECK (std::fabs (fp.ratio->get() - 3.0f) < 0.1f, "ratio = %.2f:1 (alvo 3)", fp.ratio->get());
        CHECK (std::fabs (fp.atk->get() - 10.0f) < 0.5f, "attack = %.1f ms (alvo 10)", fp.atk->get());

        FakeParams plain (false);
        const Recipe* air = nullptr;
        for (auto& rc : book) if (rc.fn == Fn::Air) air = &rc;
        juce::String log2;
        CHECK (air != nullptr && ! applyRecipe (plain, *air, log2), "plugin sem os parametros certos e recusado");
    }

    // ---- sessao completa
    std::printf ("\n[sessao: kick, baixo, hats, vocal, pad + master Techno]\n");
    const char* names[] = { "Kick", "Bass", "HiHat", "Vocal MC", "Pad" };
    const int NT = 5;
    std::vector<Track> tracks (NT);
    for (int i = 0; i < NT; ++i)
    {
        tracks[(size_t) i].p = std::make_unique<AutoMixProcessor>();
        tracks[(size_t) i].p->setTrackNameForTest (names[i]);
        tracks[(size_t) i].p->setPlayConfigDetails (2, 2, FS, BLOCK);
        tracks[(size_t) i].p->prepareToPlay (FS, BLOCK);
        tracks[(size_t) i].meter.prepare (FS);
        tracks[(size_t) i].meter.setCollect (true);
    }
    // instancia extra so para checar a deteccao pelo espectro (nome generico)
    Track autoKick; autoKick.p = std::make_unique<AutoMixProcessor>();
    autoKick.p->setTrackNameForTest ("Insert 7");
    autoKick.p->setPlayConfigDetails (2, 2, FS, BLOCK);
    autoKick.p->prepareToPlay (FS, BLOCK);

    AutoMixProcessor master;
    setChoice (master, "mode", 1);
    setChoice (master, "genre", (int) Genre::Techno);
    master.setPlayConfigDetails (2, 2, FS, BLOCK);
    master.prepareToPlay (FS, BLOCK);
    juce::AudioBuffer<float> mix (2, BLOCK);
    LoudnessMeter masterMeter; masterMeter.prepare (FS); masterMeter.setCollect (true);

    // medicao de true peak 4x no master
    juce::dsp::Oversampling<float> tpOs (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
    tpOs.initProcessing (BLOCK);
    juce::AudioBuffer<float> tpBuf (2, BLOCK);

    // energia grave do hats: entrada vs saida
    Biquad lpIn, lpOut; lpIn.lowPass (FS, 100.0); lpOut.lowPass (FS, 100.0);
    double hatLowIn = 0, hatLowOut = 0;

    // ducking: energia do grave do baixo logo depois do kick vs no fim do tempo
    double duckOn = 0, duckOff = 0; long nOn = 0, nOff = 0;
    double rawOn = 0, rawOff = 0;
    Biquad bassLp, bassLpRaw; bassLp.lowPass (FS, 120.0); bassLpRaw.lowPass (FS, 120.0);

    Synth syn;
    juce::MidiBuffer midi;
    bool finite = true;
    double maxTp = 0;
    const double learnEnd = 12.0, calibEnd = 90.0, totalEnd = 108.0;
    bool learnStopped = false;
    master.toggleGlobalLearn();     // liga o aprendizado em todas as instancias
    CHECK (SharedBus::get().learning.load() == 1, "aprendizado global ligado (%d instancias)", master.instanceCount());

    juce::MemoryBlock savedState;

    for (long blk = 0;; ++blk)
    {
        const double t0 = blk * (double) BLOCK / FS;
        if (t0 >= totalEnd) break;
        if (! learnStopped && t0 >= learnEnd) { tracks[0].p->toggleGlobalLearn(); learnStopped = true; }
        const bool measure = t0 >= calibEnd;

        for (auto& tr : tracks) tr.buf.clear();
        autoKick.buf.clear();
        for (int i = 0; i < BLOCK; ++i)
        {
            const double tt = t0 + i / FS;
            const float k = syn.kick (tt);
            float bl, br; syn.bass (bl, br);
            const float h = syn.hats (tt);
            const float v = syn.vocal (tt);
            float pl, pr; syn.pad (pl, pr);
            tracks[0].buf.setSample (0, i, k);  tracks[0].buf.setSample (1, i, k);
            tracks[1].buf.setSample (0, i, bl); tracks[1].buf.setSample (1, i, br);
            tracks[2].buf.setSample (0, i, h);  tracks[2].buf.setSample (1, i, h);
            tracks[3].buf.setSample (0, i, v);  tracks[3].buf.setSample (1, i, v);
            tracks[4].buf.setSample (0, i, pl); tracks[4].buf.setSample (1, i, pr);
            autoKick.buf.setSample (0, i, k);   autoKick.buf.setSample (1, i, k);
            if (measure)
            {
                hatLowIn += std::pow (lpIn.process (h, 0), 2.0);
                const double tb = std::fmod (tt, BEAT);
                const float raw = bassLpRaw.process (bl, 0);
                if (tb > 0.01 && tb < 0.06) rawOn += raw * raw; else if (tb > 0.30 && tb < 0.42) rawOff += raw * raw;
            }
        }

        mix.clear();
        for (int ti = 0; ti < NT; ++ti)
        {
            auto& tr = tracks[(size_t) ti];
            tr.p->processBlock (tr.buf, midi);
            finite = finite && finiteBuf (tr.buf);
            for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, tr.buf, c, 0, BLOCK);
            if (measure)
                for (int i = 0; i < BLOCK; ++i) tr.meter.push (tr.buf.getSample (0, i), tr.buf.getSample (1, i), true);
        }
        autoKick.p->processBlock (autoKick.buf, midi);

        if (measure)
            for (int i = 0; i < BLOCK; ++i)
            {
                const double tt = t0 + i / FS;
                hatLowOut += std::pow (lpOut.process (tracks[2].buf.getSample (0, i), 0), 2.0);
                const double tb = std::fmod (tt, BEAT);
                const float y = bassLp.process (tracks[1].buf.getSample (0, i), 0);
                if (tb > 0.01 && tb < 0.06) { duckOn += y * y; ++nOn; }
                else if (tb > 0.30 && tb < 0.42) { duckOff += y * y; ++nOff; }
            }

        master.processBlock (mix, midi);
        finite = finite && finiteBuf (mix);

        if (measure)
        {
            for (int i = 0; i < BLOCK; ++i) masterMeter.push (mix.getSample (0, i), mix.getSample (1, i), true);
            tpBuf.makeCopyOf (mix, true);
            juce::dsp::AudioBlock<float> b (tpBuf);
            auto up = tpOs.processSamplesUp (b);
            for (size_t c = 0; c < up.getNumChannels(); ++c)
                for (size_t j = 0; j < up.getNumSamples(); ++j)
                    maxTp = std::max (maxTp, (double) std::fabs (up.getSample ((int) c, (int) j)));
        }

        if (blk == (long) (60.0 * FS / BLOCK)) tracks[3].p->getStateInformation (savedState);
    }

    CHECK (finite, "nenhum NaN/Inf em nenhuma saida");

    std::printf ("\n[deteccao]\n");
    CHECK (autoKick.p->effectiveRole() == Role::Kick, "faixa \"Insert 7\" com kick detectada pelo espectro como: %s", roleNames[(int) autoKick.p->effectiveRole()]);
    CHECK (tracks[2].p->effectiveRole() == Role::Hats, "\"HiHat\" -> %s", roleNames[(int) tracks[2].p->effectiveRole()]);
    CHECK (tracks[1].p->effectiveGenre() == Genre::Techno, "faixas seguem o genero do master: %s", genreNames[(int) tracks[1].p->effectiveGenre()]);

    std::printf ("\n[niveis por faixa (loudness ativa da saida vs alvo)]\n");
    for (int i = 0; i < NT; ++i)
    {
        auto& tr = tracks[(size_t) i];
        const double out = tr.meter.integratedLufs();
        const float tgt = tr.p->targetLufs();
        auto L = tr.p->learnedCopy();
        CHECK (std::fabs (out - tgt) < 1.5, "%-9s saida %6.1f LUFS, alvo %6.1f (entrada %6.1f, ganho %+5.1f dB, calibrado %s)",
               names[i], out, tgt, L.inputLufs, L.gainDb + L.calibTrimDb, L.calibDone ? "sim" : "nao");
    }

    std::printf ("\n[EQ]\n");
    const double hatRed = 10.0 * std::log10 ((hatLowOut + 1e-20) / (hatLowIn + 1e-20));
    CHECK (hatRed < -20.0, "ronco de 40 Hz no hats reduzido em %.1f dB (HPF 300 Hz)", hatRed);
    {
        auto L = tracks[3].p->learnedCopy();
        bool found = false;
        for (int i = 0; i < L.numCuts; ++i) { std::printf ("         corte vocal: %.0f Hz %.1f dB\n", L.cutFreq[i], L.cutGain[i]); if (std::fabs (std::log2 (L.cutFreq[i] / 1000.0f)) < 0.2f) found = true; }
        CHECK (found, "ressonancia de 1 kHz do vocal detectada e cortada");
    }

    std::printf ("\n[sidechain kick -> baixo]\n");
    {
        const double on = 10 * std::log10 (duckOn / std::max (1L, nOn) + 1e-20), off = 10 * std::log10 (duckOff / std::max (1L, nOff) + 1e-20);
        const double rOn = 10 * std::log10 (rawOn / std::max (1L, nOn) + 1e-20), rOff = 10 * std::log10 (rawOff / std::max (1L, nOff) + 1e-20);
        const double duck = (off - on) - (rOff - rOn);
        CHECK (duck > 3.0, "grave do baixo abaixa %.1f dB quando o kick bate (perfil Techno: ate 6 dB)", duck);
    }

    std::printf ("\n[master]\n");
    {
        const double integ = masterMeter.integratedLufs();
        const double tp = 20.0 * std::log10 (maxTp + 1e-12);
        auto L = master.learnedCopy();
        CHECK (std::fabs (integ - (-8.6)) < 1.0, "loudness integrada %.2f LUFS (alvo Techno -8.6) [%d passos de calibracao, ganho %.1f + %.1f dB]", integ, L.calibIter, L.gainDb, L.calibTrimDb);
        CHECK (tp <= -0.8, "true peak %.2f dBTP (teto -1.0)", tp);
        CHECK (master.getLatencySamples() > 0, "latencia reportada ao host: %d amostras", master.getLatencySamples());
    }

    std::printf ("\n[estado salvo]\n");
    {
        AutoMixProcessor restored;
        restored.setStateInformation (savedState.getData(), (int) savedState.getSize());
        auto a = tracks[3].p->learnedCopy(), b = restored.learnedCopy();
        CHECK (b.valid && std::fabs (a.gainDb - b.gainDb) < 0.01f && a.numCuts == b.numCuts, "aprendizado restaurado do projeto (ganho %.1f dB, %d cortes)", b.gainDb, b.numCuts);
    }




    std::printf ("\n[EQ inteligente]\n");
    {
        // profundidade 0: tem que sair identico (so atrasado N amostras)
        SpectralTamer tm; tm.prepare (FS, 2); tm.setDepth (0.0f);
        std::vector<float> L (48000), R (48000), L0, R0;
        std::mt19937 rg (3); std::normal_distribution<float> nd (0.0f, 0.1f);
        for (int i = 0; i < 48000; ++i) { L[(size_t) i] = nd (rg); R[(size_t) i] = nd (rg); }
        L0 = L; R0 = R;
        for (int i = 0; i < 48000; i += 512) tm.process (L.data() + i, R.data() + i, std::min (512, 48000 - i));
        double err = 0, ref = 0;
        for (int i = 4096; i < 48000; ++i) { const double d = L[(size_t) i] - L0[(size_t) (i - SpectralTamer::N)]; err += d * d; ref += (double) L0[(size_t) i] * L0[(size_t) i]; }
        CHECK (10 * std::log10 (err / ref + 1e-30) < -60.0, "sem corte o audio passa intacto (erro %.1f dB, latencia %d)", 10 * std::log10 (err / ref + 1e-30), SpectralTamer::N);

        // ressonancia de 3 kHz em cima de ruido: tem que cair, e o resto ficar parecido
        SpectralTamer t2; t2.prepare (FS, 2); t2.setDepth (0.8f); t2.setRange (250.0f, 12000.0f);
        std::vector<float> x (96000), y;
        for (int i = 0; i < 96000; ++i) x[(size_t) i] = nd (rg) * 0.3f + 0.3f * (float) std::sin (2 * kPi * 3000.0 * i / FS);
        y = x;
        for (int i = 0; i < 96000; i += 512) t2.process (y.data() + i, nullptr, std::min (512, 96000 - i));
        // filtro de banda bem ingreme (o seno de 3 kHz e 25 dB mais alto que o ruido)
        auto band = [&] (const std::vector<float>& v, double f, int off)
        {
            Biquad hp[4], lp[4];
            for (auto& h : hp) h.highPass (FS, f * 0.85);
            for (auto& l : lp) l.lowPass (FS, f * 1.15);
            double e = 0;
            for (int i = 48000 + off; i < 96000 + std::min (0, off); ++i)
            {
                float z = v[(size_t) i];
                for (auto& h : hp) z = h.process (z, 0);
                for (auto& l : lp) z = l.process (z, 0);
                e += z * z;
            }
            return e;
        };
        const double resDrop = 10 * std::log10 (band (y, 3000, 0) / band (x, 3000, -SpectralTamer::N));
        const double restDrop = 10 * std::log10 (band (y, 500, 0) / band (x, 500, -SpectralTamer::N));
        CHECK (resDrop < -6.0, "ressonancia de 3 kHz cortada em %.1f dB", resDrop);
        CHECK (std::fabs (restDrop) < 1.5, "resto do espectro quase intacto (%.1f dB em 500 Hz)", restDrop);
    }

    std::printf ("\n[rap / trap experimental]\n");
    {
        // 808 quase so seno: o AutoMix deve criar harmonicos acima de 150 Hz sem mexer no sub
        AutoMixProcessor p8;
        p8.setTrackNameForTest ("808");
        setChoice (p8, "genre", (int) Genre::TrapExp);
        p8.setPlayConfigDetails (2, 2, FS, BLOCK);
        p8.prepareToPlay (FS, BLOCK);
        juce::AudioBuffer<float> b (2, BLOCK);
        double ph8 = 0;
        Biquad subIn, subOut, midIn, midOut, midIn2, midOut2;
        subIn.lowPass (FS, 90.0); subOut.lowPass (FS, 90.0);
        midIn.highPass (FS, 200.0); midOut.highPass (FS, 200.0); midIn2.lowPass (FS, 1500.0); midOut2.lowPass (FS, 1500.0);
        double eSubIn = 0, eSubOut = 0, eMidIn = 0, eMidOut = 0;
        auto run8 = [&] (double secs, bool measure)
        {
            for (int k = 0; k < (int) (secs * FS / BLOCK); ++k)
            {
                for (int i = 0; i < BLOCK; ++i)
                {
                    const double tb = std::fmod (ph8 / FS, 0.75);
                    const float x = (float) (0.6 * std::exp (-tb / 0.6) * std::sin (2 * kPi * 45.0 * ph8 / FS));
                    b.setSample (0, i, x); b.setSample (1, i, x); ph8 += 1;
                    if (measure) { const float si = subIn.process (x, 0), mi = midIn2.process (midIn.process (x, 0), 0); eSubIn += si * si; eMidIn += mi * mi; }
                }
                p8.processBlock (b, midi);
                if (measure)
                    for (int i = 0; i < BLOCK; ++i)
                    {
                        const float y = b.getSample (0, i);
                        const float so = subOut.process (y, 0), mo = midOut2.process (midOut.process (y, 0), 0);
                        eSubOut += so * so; eMidOut += mo * mo;
                    }
            }
        };
        p8.toggleGlobalLearn(); run8 (4.0, false); p8.toggleGlobalLearn(); run8 (8.0, false); run8 (4.0, true);
        const double before = 10 * std::log10 ((eMidIn + 1e-20) / (eSubIn + 1e-20));
        const double after = 10 * std::log10 ((eMidOut + 1e-20) / (eSubOut + 1e-20));
        CHECK (after - before > 12.0, "808: harmonicos audiveis no celular (+%.1f dB em 200-1500 Hz em relacao ao sub)", after - before);
        CHECK (after < -3.0, "808: o sub continua dominando (harmonicos %.1f dB abaixo do sub)", -after);
        CHECK (finiteBuf (b), "808: audio valido");
    }


    std::printf ("\n[so no master: Rap / Trap Experimental]\n");
    {
        // mix crua (sem AutoMix nos canais), com agudos de mais e sub de menos
        AutoMixProcessor mp;
        setChoice (mp, "mode", 1);
        setChoice (mp, "genre", (int) Genre::TrapExp);
        mp.setPlayConfigDetails (2, 2, FS, BLOCK);
        mp.prepareToPlay (FS, BLOCK);
        Synth sy;
        juce::AudioBuffer<float> b (2, BLOCK);
        SpectrumLearner sIn, sOut; sIn.prepare (FS); sOut.prepare (FS);
        std::vector<float> fb ((size_t) SpectrumLearner::size * 2);
        juce::dsp::FFT f (SpectrumLearner::order);
        LoudnessMeter lm; lm.prepare (FS); lm.setCollect (true);
        juce::dsp::Oversampling<float> os (2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
        os.initProcessing (BLOCK);
        juce::AudioBuffer<float> tb (2, BLOCK);
        double tp = 0;
        Biquad tiltHi; tiltHi.highShelf (FS, 3000.0, 6.0);     // mix brilhante demais
        auto runM = [&] (double secs, bool measure)
        {
            for (int k = 0; k < (int) (secs * FS / BLOCK); ++k)
            {
                const double t0 = k * (double) BLOCK / FS;
                for (int i = 0; i < BLOCK; ++i)
                {
                    const double tt = t0 + i / FS;
                    float bl, br, pl, pr; sy.bass (bl, br); sy.pad (pl, pr);
                    const float m = 0.6f * sy.kick (tt) + 0.5f * bl + sy.hats (tt) + sy.vocal (tt) + pl;
                    const float x = tiltHi.process (m, 0) * 0.5f;
                    b.setSample (0, i, x); b.setSample (1, i, tiltHi.process (m + 0.5f * (br - bl) + (pr - pl), 1) * 0.5f);
                    if (measure && sIn.push (x)) { sIn.takeFrame (fb.data()); f.performFrequencyOnlyForwardTransform (fb.data(), true); sIn.accumulate (fb.data()); }
                }
                mp.processBlock (b, midi);
                if (measure)
                {
                    for (int i = 0; i < BLOCK; ++i)
                    {
                        lm.push (b.getSample (0, i), b.getSample (1, i), true);
                        if (sOut.push (b.getSample (0, i))) { sOut.takeFrame (fb.data()); f.performFrequencyOnlyForwardTransform (fb.data(), true); sOut.accumulate (fb.data()); }
                    }
                    tb.makeCopyOf (b, true);
                    juce::dsp::AudioBlock<float> blk (tb);
                    auto up = os.processSamplesUp (blk);
                    for (size_t c = 0; c < 2; ++c) for (size_t j = 0; j < up.getNumSamples(); ++j) tp = std::max (tp, (double) std::fabs (up.getSample ((int) c, (int) j)));
                }
            }
        };
        mp.toggleGlobalLearn(); runM (12.0, false); mp.toggleGlobalLearn(); runM (45.0, false); runM (12.0, true);

        auto err = [&] (const SpectrumLearner& sl)
        {
            std::array<float, SpectrumLearner::numBands> d {}; sl.bandsDb (d);
            double sm = 0, st = 0; int c = 0;
            for (int k = 0; k < SpectrumLearner::numBands; ++k) { const float fq = SpectrumLearner::bandFreq (k); if (fq < 100 || fq > 10000 || d[(size_t) k] < -140) continue; sm += d[(size_t) k]; st += targetCurveDb (Genre::TrapExp, fq); ++c; }
            double e = 0; int n = 0;
            for (int k = 0; k < SpectrumLearner::numBands; ++k) { const float fq = SpectrumLearner::bandFreq (k); if (fq < 60 || fq > 12000 || d[(size_t) k] < -140) continue; const double dv = (d[(size_t) k] - sm / c) - (targetCurveDb (Genre::TrapExp, fq) - st / c); e += dv * dv; ++n; }
            return std::sqrt (e / n);
        };
        const double eIn = err (sIn), eOut = err (sOut);
        auto L = mp.learnedCopy();
        std::printf ("         EQ aplicado:"); for (int i = 0; i < 9; ++i) std::printf (" %.0fHz %+.1f", masterEqFreqs[i], L.eqGain[i]); std::printf ("\n");
        CHECK (eOut < eIn - 1.0, "espectro mais perto do alvo do genero (erro %.1f dB -> %.1f dB)", eIn, eOut);
        CHECK (std::fabs (lm.integratedLufs() - (-8.0)) < 1.0, "loudness %.2f LUFS (alvo -8.0)", lm.integratedLufs());
        CHECK (20 * std::log10 (tp) <= -0.8, "true peak %.2f dBTP", 20 * std::log10 (tp));
        CHECK (finiteBuf (b), "audio valido");
    }


    std::printf ("\n[modo VOZ: comandos em texto]\n");
    {
        const auto def = voiceDefaults (Genre::TrapExp);
        auto r1 = applyVoiceCommand ("faz a minha voz ficar mais brilhante, com reverb de igreja e autotune forte", def, Genre::TrapExp);
        CHECK (r1.settings.air > def.air + 1.5f && r1.settings.reverb >= 0.3f && r1.settings.room > 0.9f, "brilho + reverb de igreja (ar %.1f dB, reverb %.2f, sala %.2f)", r1.settings.air, r1.settings.reverb, r1.settings.room);
        CHECK (r1.settings.tune > 0.7f && r1.settings.tuneSpeed > 0.9f, "autotune forte = robotico (afinacao %.2f, velocidade %.2f)", r1.settings.tune, r1.settings.tuneSpeed);
        auto r2 = applyVoiceCommand ("voz mais grave e encorpada, sem autotune, em lá menor", r1.settings, Genre::TrapExp);
        CHECK (r2.settings.body > r1.settings.body && r2.settings.tune == 0.0f, "mais grave e sem autotune (corpo %.1f dB)", r2.settings.body);
        CHECK (r2.keyIndex == 1 + 9 + 12, "\"em la menor\" -> %s", r2.keyIndex > 0 ? keyNamesPt[r2.keyIndex - 1] : "nada");
        auto r3 = applyVoiceCommand ("quero a voz do beat bem colada, com eco e um pouco de dobra", def, Genre::TrapExp);
        CHECK (r3.keyIndex < 0, "\"voz do beat\" nao vira tom de Do");
        CHECK (r3.settings.delay > def.delay && r3.settings.width > 0.1f && r3.settings.width < 0.4f, "colada + eco + um pouco de dobra (eco %.2f, dobra %.2f)", r3.settings.delay, r3.settings.width);
        auto r4 = applyVoiceCommand ("efeito de rádio, voz seca", def, Genre::TrapExp);
        CHECK (r4.settings.telephone > 0.5f && r4.settings.reverb == 0.0f && r4.settings.delay == 0.0f, "radio + voz seca");
        auto r5 = applyVoiceCommand ("blablabla", def, Genre::TrapExp);
        CHECK (r5.changes.empty(), "pedido sem sentido nao muda nada");

        // deteccao de tom: arpejo de La menor
        SpectrumLearner sl; sl.prepare (FS);
        std::vector<float> fb ((size_t) SpectrumLearner::size * 2);
        juce::dsp::FFT f (SpectrumLearner::order);
        const double notes[] = { 220.0, 261.63, 329.63, 440.0, 293.66, 349.23, 220.0, 164.81, 246.94, 196.0 };
        for (int i = 0; i < (int) FS * 10; ++i)
        {
            const double fr = notes[(i / (int) (FS * 0.5)) % 10];
            const float x = 0.3f * (float) (std::sin (2 * kPi * fr * i / FS) + 0.4 * std::sin (4 * kPi * fr * i / FS));
            if (sl.push (x)) { sl.takeFrame (fb.data()); f.performFrequencyOnlyForwardTransform (fb.data(), true); sl.accumulate (fb.data()); }
        }
        const int k = detectKey (sl.chroma);
        CHECK (k == 22 || k == 1, "tom detectado de um arpejo em La menor: %s", k > 0 ? keyNamesPt[k - 1] : "?");

        // cadeia de voz: audio valido, de-esser age, reverb deixa cauda
        VoiceChain vc; vc.prepare (FS, BLOCK);
        VoiceSettings vs = r1.settings; vs.deess = 1.0f;
        vc.set (vs, 140.0, 1.0f);
        std::vector<float> L ((size_t) FS * 3, 0.0f), R;
        std::mt19937 rg (5); std::normal_distribution<float> nd (0.0f, 0.2f);
        Biquad hp; hp.highPass (FS, 7000.0);
        for (int i = 0; i < (int) FS * 2; ++i) L[(size_t) i] = 0.2f * (float) std::sin (2 * kPi * 200.0 * i / FS) + (i % 24000 < 3000 ? hp.process (nd (rg), 0) * 2.0f : 0.0f);
        R = L;
        float maxDe = 0;
        for (int i = 0; i < (int) L.size(); i += BLOCK) { const int n = std::min (BLOCK, (int) L.size() - i); vc.process (L.data() + i, R.data() + i, n); maxDe = std::max (maxDe, vc.deessDb); }
        bool fin = true; for (float x : L) fin = fin && std::isfinite (x);
        double tail = 0; for (int i = (int) (FS * 2.2); i < (int) (FS * 2.6); ++i) tail += L[(size_t) i] * L[(size_t) i];
        CHECK (fin, "cadeia de voz: audio valido");
        CHECK (maxDe > 3.0f, "de-esser segurou o 's' em %.1f dB", maxDe);
        CHECK (tail > 1e-6, "reverb de igreja deixa cauda depois da voz parar");

        // processador no modo VOZ: aprende, calibra e chega no alvo
        AutoMixProcessor vp;
        setChoice (vp, "mode", 2);
        setChoice (vp, "genre", (int) Genre::TrapExp);
        vp.setPlayConfigDetails (2, 2, FS, BLOCK);
        vp.prepareToPlay (FS, BLOCK);
        vp.applyVoiceText ("autotune forte, eco, voz colada");
        Synth sv; juce::AudioBuffer<float> b (2, BLOCK); LoudnessMeter lm; lm.prepare (FS); lm.setCollect (true);
        auto runV = [&] (double secs, bool meas)
        {
            for (int kb = 0; kb < (int) (secs * FS / BLOCK); ++kb)
            {
                for (int i = 0; i < BLOCK; ++i) { const float x = sv.vocal (kb * (double) BLOCK / FS + i / FS); b.setSample (0, i, x); b.setSample (1, i, x); }
                vp.processBlock (b, midi);
                if (meas) for (int i = 0; i < BLOCK; ++i) lm.push (b.getSample (0, i), b.getSample (1, i), true);
            }
        };
        vp.toggleGlobalLearn(); runV (6.0, false); vp.toggleGlobalLearn(); runV (14.0, false); runV (8.0, true);
        CHECK (vp.effectiveRole() == Role::Vocal, "modo VOZ trata o canal como vocal");
        CHECK (std::fabs (lm.integratedLufs() - vp.targetLufs()) < 1.5, "voz em %.1f LUFS (alvo %.1f)", lm.integratedLufs(), vp.targetLufs());
        CHECK (vp.voiceReply().startsWith ("Feito"), "resposta do sapinho: %s", vp.voiceReply().toRawUTF8());
    }

    std::printf ("\n[voz: pitch e formante]\n");
    {
        const int len = (int) FS * 3;
        auto vowel = [&] (double f0, std::vector<float>& out)
        {   // trem de pulsos filtrado por dois formantes (vogal "a": ~700 e ~1200 Hz)
            out.assign ((size_t) len, 0.0f);
            Biquad f1, f2; f1.peak (FS, 700.0, 4.0, 18.0); f2.peak (FS, 1200.0, 4.0, 15.0);
            Biquad lp; lp.lowPass (FS, 3500.0);
            double ph = 0;
            for (int i = 0; i < len; ++i)
            {
                ph += f0 / FS; float x = 0.0f;
                if (ph >= 1.0) { ph -= 1.0; x = 1.0f; }
                out[(size_t) i] = 0.05f * lp.process (f2.process (f1.process (x, 0), 0), 0);
            }
        };
        auto spectrum = [&] (const std::vector<float>& x, std::vector<float>& mag)
        {
            const int ord = 16, NN = 1 << ord;
            juce::dsp::FFT f (ord);
            std::vector<float> d ((size_t) NN * 2, 0.0f);
            const int off = (int) FS;   // pula o comeco (latencia/assentamento)
            for (int i = 0; i < NN && off + i < (int) x.size(); ++i) d[(size_t) i] = x[(size_t) (off + i)] * (0.5f - 0.5f * (float) std::cos (2 * kPi * i / NN));
            f.performFrequencyOnlyForwardTransform (d.data(), true);
            mag.assign (d.begin(), d.begin() + NN / 2);
            return FS / NN;
        };
        auto f0Of = [&] (const std::vector<float>& x)
        {   // autocorrelacao normalizada (60..600 Hz) com interpolacao parabolica
            const int a = (int) FS, W = 8192;
            auto r = [&] (int lag) { double s = 0, e1 = 0, e2 = 0; for (int i = 0; i < W; ++i) { const double p = x[(size_t) (a + i)], q = x[(size_t) (a + i + lag)]; s += p * q; e1 += p * p; e2 += q * q; } return s / std::sqrt (e1 * e2 + 1e-30); };
            const int lo = (int) (FS / 600), hi = (int) (FS / 60);
            std::vector<double> c ((size_t) hi + 2);
            double mx = -1; for (int l = lo; l <= hi + 1; ++l) { c[(size_t) l] = r (l); mx = std::max (mx, c[(size_t) l]); }
            int best = lo;
            for (int l = lo + 1; l <= hi; ++l)   // primeiro pico alto (evita subharmonicas)
                if (c[(size_t) l] > 0.9 * mx && c[(size_t) l] >= c[(size_t) l - 1] && c[(size_t) l] >= c[(size_t) l + 1]) { best = l; break; }
            const double y0 = c[(size_t) best - 1], y1 = c[(size_t) best], y2 = c[(size_t) best + 1];
            const double d = 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2 + 1e-30);
            return FS / (best + d);
        };
        auto centroid = [&] (const std::vector<float>& x)
        {
            std::vector<float> m; const double bin = spectrum (x, m);
            double a = 0, w = 0;
            for (int k = (int) (200 / bin); k < (int) (3500 / bin); ++k) { a += m[(size_t) k] * m[(size_t) k] * k * bin; w += m[(size_t) k] * m[(size_t) k]; }
            return a / (w + 1e-30);
        };
        auto shift = [&] (std::vector<float> x, float p, float f)
        {
            PitchShifter ps; ps.prepare (FS);
            std::vector<float> r = x;
            for (int i = 0; i < len; i += BLOCK) ps.process (x.data() + i, r.data() + i, std::min (BLOCK, len - i), p, f);
            return x;
        };
        auto rms = [&] (const std::vector<float>& x) { double a = 0; for (int i = (int) FS; i < len; ++i) a += x[(size_t) i] * x[(size_t) i]; return std::sqrt (a / (len - FS)); };

        std::vector<float> v; vowel (150.0, v);
        const double c0 = centroid (v);
        CHECK (std::fabs (f0Of (v) / 150.0 - 1.0) < 0.01, "medidor: vogal original em %.1f Hz", f0Of (v));
        auto same = shift (v, 0.0f, 0.0f);
        CHECK (std::fabs (20 * std::log10 (rms (same) / rms (v))) < 1.0, "pitch 0: volume preservado (%.2f dB)", 20 * std::log10 (rms (same) / rms (v)));
        auto up5 = shift (v, 5.0f, 0.0f);
        const double e5 = 150.0 * std::pow (2.0, 5.0 / 12.0), m5 = f0Of (up5);
        CHECK (std::fabs (m5 / e5 - 1.0) < 0.01, "pitch +5: %.1f Hz (esperado %.1f)", m5, e5);
        auto dn7 = shift (v, -7.0f, 0.0f);
        const double e7 = 150.0 * std::pow (2.0, -7.0 / 12.0), m7 = f0Of (dn7);
        CHECK (std::fabs (m7 / e7 - 1.0) < 0.01, "pitch -7: %.1f Hz (esperado %.1f)", m7, e7);
        auto up7 = shift (v, 7.0f, 0.0f);
        const double cKeep = centroid (up7);
        CHECK (std::fabs (cKeep / c0 - 1.0) < 0.15, "pitch +7 com formante 0: timbre mantido (centroide %.0f -> %.0f Hz)", c0, cKeep);
        auto chip = shift (v, 7.0f, 7.0f);
        const double cChip = centroid (chip);
        CHECK (cChip / c0 > 1.3, "pitch +7 com formante +7 (esquilo): formantes sobem (centroide %.0f -> %.0f Hz)", c0, cChip);
        auto thick = shift (v, 0.0f, -4.0f);
        CHECK (centroid (thick) / c0 < 0.9 && std::fabs (f0Of (thick) / 150.0 - 1.0) < 0.01, "formante -4 sem pitch: mesma nota (%.1f Hz), timbre mais grosso", f0Of (thick));
        bool fin = true; for (auto* b : { &up5, &dn7, &up7, &chip, &thick }) for (float x : *b) fin = fin && std::isfinite (x);
        CHECK (fin, "pitch shifter: audio valido");

        // comandos de pitch
        VoiceSettings def = voiceDefaults (Genre::TrapExp);
        auto y = applyVoiceCommand ("estilo yurichan", def, Genre::TrapExp);
        CHECK (y.pitch == 2.0f && y.formant == 1.0f && y.settings.tune > 0.8f && y.settings.reverb >= 0.3f, "estilo yurichan: pitch %+.0f, formante %+.0f, autotune %.0f%%, reverb %.0f%%", y.pitch, y.formant, y.settings.tune * 100, y.settings.reverb * 100);
        auto a1 = applyVoiceCommand ("pitch +3", def, Genre::TrapExp);
        CHECK (a1.pitch == 3.0f, "\"pitch +3\" -> %+.1f", a1.pitch);
        auto a2 = applyVoiceCommand ("sobe um tom", def, Genre::TrapExp, 3.0f, 0.0f);
        CHECK (a2.pitch == 5.0f && a2.keyIndex < 0, "\"sobe um tom\" (de +3) -> %+.1f (tom e 2 semitons, nao mexe na escala)", a2.pitch);
        auto a3 = applyVoiceCommand ("desce meio tom", def, Genre::TrapExp);
        CHECK (a3.pitch == -1.0f, "\"desce meio tom\" -> %+.1f", a3.pitch);
        auto a4 = applyVoiceCommand ("voz de esquilo", def, Genre::TrapExp);
        CHECK (a4.pitch == 7.0f && a4.formant == 7.0f, "\"voz de esquilo\" -> pitch %+.0f / formante %+.0f", a4.pitch, a4.formant);
        auto a5 = applyVoiceCommand ("voz de demônio", def, Genre::TrapExp);
        CHECK (a5.pitch < -5.0f && a5.settings.width == def.width, "\"voz de demonio\" -> pitch %+.0f (sem disparar o estilo emo)", a5.pitch);
        auto a6 = applyVoiceCommand ("formante -2", def, Genre::TrapExp, 4.0f, 0.0f);
        CHECK (a6.formant == -2.0f && a6.pitch == 4.0f, "\"formante -2\" -> formante %+.0f, pitch mantido %+.0f", a6.formant, a6.pitch);
        auto a7 = applyVoiceCommand ("pitch mais grave", def, Genre::TrapExp);
        CHECK (a7.pitch == -2.0f && a7.settings.body == def.body, "\"pitch mais grave\" -> %+.0f (nao mexe no EQ)", a7.pitch);
        auto a8 = applyVoiceCommand ("tira o pitch", def, Genre::TrapExp, 5.0f, 3.0f);
        CHECK (a8.pitch == 0.0f && a8.formant == 0.0f, "\"tira o pitch\" -> volta ao original");
        auto a9 = applyVoiceCommand ("voz mais aguda", def, Genre::TrapExp);
        CHECK (a9.pitch == 2.0f && a9.settings.air == def.air, "\"voz mais aguda\" -> pitch %+.0f", a9.pitch);
        auto a10 = applyVoiceCommand ("mais brilho e reverb", def, Genre::TrapExp);
        CHECK (std::isnan (a10.pitch), "pedido sem pitch nao mexe no pitch");

        // processador: o Auto-Tune afina no tom compensado e a latencia entra no PDC
        AutoMixProcessor vp;
        setChoice (vp, "mode", 2);
        vp.setPlayConfigDetails (2, 2, FS, BLOCK);
        vp.prepareToPlay (FS, BLOCK);
        vp.applyVoiceText ("em la menor, pitch +2");
        CHECK (vp.effectiveKey() == 22 && vp.tuneKey() == 20, "musica em %s, pitch +2: Auto-Tune afina em %s", keyNamesPt[vp.effectiveKey() - 1], keyNamesPt[vp.tuneKey() - 1]);
        juce::AudioBuffer<float> b (2, BLOCK);
        for (int kb = 0; kb < 20; ++kb)
        {
            for (int i = 0; i < BLOCK; ++i) { const float x = v[(size_t) (kb * BLOCK + i)]; b.setSample (0, i, x); b.setSample (1, i, x); }
            vp.processBlock (b, midi);
        }
        CHECK (vp.getLatencySamples() >= 1792 && finiteBuf (b), "latencia do pitch reportada ao host: %d amostras", vp.getLatencySamples());
        vp.applyVoiceText ("sem pitch");
        vp.processBlock (b, midi);
        CHECK (vp.getLatencySamples() < 1792 && vp.tuneKey() == 22, "sem pitch: sem latencia extra e Auto-Tune volta para %s", keyNamesPt[vp.tuneKey() - 1]);
    }

    std::printf ("\n[cadeia de plugins externos]\n");
    {
        // faixa com um plugin externo que sobe 6 dB: a calibracao tem que compensar
        AutoMixProcessor tp;
        tp.setTrackNameForTest ("Pad");
        tp.setPlayConfigDetails (2, 2, FS, BLOCK);
        tp.prepareToPlay (FS, BLOCK);
        Synth s2;
        juce::AudioBuffer<float> b (2, BLOCK);
        LoudnessMeter m; m.prepare (FS); m.setCollect (true);
        auto runFor = [&] (double secs, bool measure)
        {
            for (int k = 0; k < (int) (secs * FS / BLOCK); ++k)
            {
                for (int i = 0; i < BLOCK; ++i) { float l, r; s2.pad (l, r); b.setSample (0, i, l); b.setSample (1, i, r); }
                tp.processBlock (b, midi);
                if (measure) for (int i = 0; i < BLOCK; ++i) m.push (b.getSample (0, i), b.getSample (1, i), true);
            }
        };
        tp.toggleGlobalLearn(); runFor (4.0, false); tp.toggleGlobalLearn(); runFor (0.1, false);
        auto ch = std::make_unique<HostedChain>();
        ch->plugins.push_back (std::make_unique<FakePlugin> (6.0f));
        ch->labels.add ("Fake +6 dB");
        tp.setChainForTest (std::move (ch));
        runFor (10.0, false);
        runFor (5.0, true);
        const double out = m.integratedLufs();
        CHECK (std::fabs (out - tp.targetLufs()) < 1.5, "com plugin externo (+6 dB) a saida ficou em %.1f LUFS (alvo %.1f)", out, tp.targetLufs());

        // plugin que explode o sinal: a cadeia desliga e o audio continua valido
        auto bad = std::make_unique<HostedChain>();
        bad->plugins.push_back (std::make_unique<FakePlugin> (0.0f, true));
        tp.setChainForTest (std::move (bad));
        runFor (0.5, false);
        CHECK (tp.chainHasFailed() && finiteBuf (b) && b.getMagnitude (0, BLOCK) < 2.0f, "plugin que explode e desligado na hora (pico %.2f)", b.getMagnitude (0, BLOCK));
    }

    std::printf ("\n%s (%d falhas)\n", failures == 0 ? "TODOS OS TESTES PASSARAM" : "HA FALHAS", failures);
    return failures == 0 ? 0 : 1;
}
