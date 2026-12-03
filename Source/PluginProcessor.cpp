#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace amu
{

static constexpr float kKickRefLufs = -18.0f;   // nivel de referencia do kick na mixagem (antes do master)

static juce::StringArray toArray (const char* const* names, int n)
{
    juce::StringArray a;
    for (int i = 0; i < n; ++i) a.add (juce::String::fromUTF8 (names[i]));
    return a;
}

juce::AudioProcessorValueTreeState::ParameterLayout AutoMixProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Modo", StringArray { "Faixa", "Master", "Voz" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "role", 1 }, "Instrumento", toArray (roleNames, (int) Role::Count), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "genre", 1 }, "Genero", toArray (genreNames, (int) Genre::Count), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Intensidade", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "trim", 1 }, "Ajuste de volume", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "active", 1 }, "Processamento ativo", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "external", 1 }, "Usar meus plugins", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "smarteq", 1 }, "EQ inteligente", true));
    {
        StringArray keys { "Automatico" };
        for (int i = 0; i < 24; ++i) keys.add (keyNamesPt[i]);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Tom", keys, 0));
    }
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch", 1 }, "Pitch da voz", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("st")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "formant", 1 }, "Formante da voz", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("st")));
    return l;
}

AutoMixProcessor::AutoMixProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pMode   = apvts.getRawParameterValue ("mode");
    pRole   = apvts.getRawParameterValue ("role");
    pGenre  = apvts.getRawParameterValue ("genre");
    pAmount = apvts.getRawParameterValue ("amount");
    pTrim   = apvts.getRawParameterValue ("trim");
    pActive = apvts.getRawParameterValue ("active");
    pExternal = apvts.getRawParameterValue ("external");
    pSmartEq = apvts.getRawParameterValue ("smarteq");
    pKey = apvts.getRawParameterValue ("key");
    pPitch = apvts.getRawParameterValue ("pitch");
    pFormant = apvts.getRawParameterValue ("formant");
    voiceSet = voiceDefaults (Genre::TrapExp);
    slotIndex = SharedBus::get().acquire();
    startTimer (300);
}

AutoMixProcessor::~AutoMixProcessor()
{
    stopTimer();
    {
        const juce::SpinLock::ScopedLockType sl (chainLock);
        chain.reset();
    }
    SharedBus::get().release (slotIndex);
}

bool AutoMixProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

bool AutoMixProcessor::isMaster() const { return (int) std::lround (pMode->load()) == 1; }
bool AutoMixProcessor::isVoice() const  { return (int) std::lround (pMode->load()) == 2; }

void AutoMixProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = std::max (1, samplesPerBlock);
    const int nch = std::max (1, std::min (2, getTotalNumOutputChannels()));

    meterIn.prepare (sr);
    meterOut.prepare (sr);
    meterOut.setCollect (true);
    spectrum.prepare (sr);
    fft = std::make_unique<juce::dsp::FFT> (SpectrumLearner::order);
    fftBuf.assign ((size_t) SpectrumLearner::size * 2, 0.0f);
    chunkLen = std::max (1, (int) std::lround (sr * 0.005));
    chunkDb.clear();
    chunkDb.reserve (250000);   // ~20 min de pedacos de 5 ms

    comp.prepare (sr);
    glue.prepare (sr);
    kickEnv.prepare (sr, 1.0f, 60.0f);
    vocalEnv.prepare (sr, 10.0f, 200.0f);
    duckSmooth.prepare (sr, 1.0f, 30.0f);
    glueRms.prepare (sr, 40.0f, 40.0f);

    oversampler = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) nch, 2,
                    juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing ((size_t) maxBlock);
    const int la = std::max (1, (int) std::lround (sr * 0.0015));   // 1.5 ms de lookahead
    limiter.prepare (sr * 4.0, nch, 1000.0f * (float) (la * 4) / (float) (sr * 4.0), 80.0f);
    // estagio final de true peak: deteccao com 4x oversampling (so na deteccao) e limiter com lookahead
    tpOs = std::make_unique<juce::dsp::Oversampling<float>> ((size_t) nch, 2,
                    juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    tpOs->initProcessing ((size_t) maxBlock);
    tpBuf.setSize (nch, maxBlock, false, true, true);
    const int tpLat = (int) std::lround (tpOs->getLatencyInSamples());
    tpLimiter.prepare (sr, nch, 1.5f, 60.0f, tpLat);
    masterLatency = (int) std::lround (oversampler->getLatencyInSamples()) + la + tpLimiter.latency();

    for (auto* b : { &hpf1, &hpf2, &cuts[0], &cuts[1], &cuts[2], &shelf, &vocalDip, &lofiLp, &vocalDetHp, &vocalDetLp, &mLow, &mHigh, &mLp })
        b->reset();
    monoSplit.reset(); duckSplit.reset(); kickDetSplit.reset(); mMono.reset();
    smoothGain = 1.0f; smoothPost = 1.0f; kickPeak = 0.0f; vocalPeakDb = -100.0f; curDipDb = 0.0f;
    cfgKey = -1;
    scratch.setSize (2, maxBlock, false, true, true);
    tamer.prepare (sr, nch);
    voice.prepare (sr, maxBlock);
    shifter.prepare (sr);
    shifterWasActive = false;
    mTamer.prepare (sr, nch);
    mband.prepare (sr);
    mSubSplit.reset(); mHarmEnv = 0.0f;
    for (auto& b : mEq) b.reset();
    for (auto* b : { &mSideHi, &mHarmHp1, &mHarmHp2 }) b->reset();
    for (auto& d : dly) d.assign ((size_t) (sr * 0.6) + 8, 0.0f);
    harmEnv = 0.0f;
    harmRel = (float) std::exp (-1.0 / (0.3 * sr));
    dlyPos = 0;
    for (auto* b : { &harmHp1, &harmHp2, &presence, &slapHp, &slapLp }) b->reset();
    {
        const juce::SpinLock::ScopedLockType sl (chainLock);
        if (chain != nullptr)
            for (auto& pl : chain->plugins) pl->prepareToPlay (sr, maxBlock);
    }
    setLatencySamples ((isMaster() ? masterLatency : 0) + chainLatency.load());
}

float AutoMixProcessor::trackTargetLufs (Role r, Genre g) const
{
    const auto& p = roleProfiles[(int) r];
    const auto& gg = genreProfiles[(int) g];
    float t = kKickRefLufs + p.relLevelDb;
    switch (r)
    {
        case Role::Kick:                      t += gg.kickAdj; break;
        case Role::Sub808: case Role::Bass:   t += gg.subAdj; break;
        case Role::Vocal:  case Role::BackVox:t += gg.vocalAdj; break;
        case Role::Hats:   case Role::Perc:   t += gg.percAdj; break;
        case Role::Lead: case Role::Keys: case Role::Guitar: case Role::Pad: t += gg.melodicAdj; break;
        default: break;
    }
    return t;
}

Role AutoMixProcessor::roleFromSpectrum (const std::array<float, SpectrumLearner::numBands>& db, float crest, float dynFrac) const
{
    double total = 0, low = 0, fsum = 0;
    for (int k = 0; k < SpectrumLearner::numBands; ++k)
    {
        if (db[(size_t) k] < -140.0f) continue;
        const double p = std::pow (10.0, db[(size_t) k] / 10.0);
        const double f = SpectrumLearner::bandFreq (k);
        total += p; fsum += p * f;
        if (f < 120.0) low += p;
    }
    if (total <= 0) return Role::Other;
    const double lowFrac = low / total, centroid = fsum / total;
    if (lowFrac > 0.45) return dynFrac > 0.15f ? Role::Kick : (lowFrac > 0.7 ? Role::Sub808 : Role::Bass);
    if (centroid > 5000.0) return Role::Hats;
    if (crest > 15.0f && centroid > 1000.0) return Role::Perc;
    return Role::Other;
}

void AutoMixProcessor::toggleGlobalLearn()
{
    auto& bus = SharedBus::get();
    const int now = bus.learning.load() ? 0 : 1;
    if (now) bus.learnGeneration.fetch_add (1);
    bus.learning.store (now);
}

void AutoMixProcessor::startLearn()
{
    amLearning = true;
    meterIn.resetAll();
    meterIn.setCollect (true);
    spectrum.reset();
    learnPeak = 0.0f;
    chunkDb.clear(); chunkAcc = 0; chunkCount = 0;
    sLL = sRR = sLR = 0;
}

void AutoMixProcessor::finishLearn()
{
    amLearning = false;
    meterIn.setCollect (false);

    const double lufs = meterIn.integratedLufs();
    if (lufs < -70.0 || meterIn.activeBlocks() < 10)
        return;   // pouco sinal: mantem o que ja estava

    std::array<float, SpectrumLearner::numBands> db {};
    spectrum.bandsDb (db);
    const float crest = gainToDb (learnPeak) - (float) lufs;

    // fracao do tempo ativo em que o som esta 12 dB abaixo do seu nivel alto (p95)
    float dynFrac = 0.0f;
    {
        std::vector<float> act;
        act.reserve (chunkDb.size());
        for (float v : chunkDb) if (v > -60.0f) act.push_back (v);
        if (act.size() > 20)
        {
            std::vector<float> srt (act);
            std::nth_element (srt.begin(), srt.begin() + (long) (srt.size() * 95 / 100), srt.end());
            const float p95 = srt[srt.size() * 95 / 100];
            size_t lowCount = 0;
            for (float v : act) if (v < p95 - 12.0f) ++lowCount;
            dynFrac = (float) lowCount / (float) act.size();
        }
    }

    Learned L;
    L.valid = true;
    L.inputLufs = (float) lufs;
    L.detectedRole = (int) roleFromSpectrum (db, crest, dynFrac);
    L.detectedKey = detectKey (spectrum.chroma);
    L.crest = crest;
    L.dynFrac = dynFrac;
    L.corr = (sLL > 0 && sRR > 0) ? (float) (sLR / std::sqrt (sLL * sRR)) : 1.0f;
    {
        double tot = 0, hiE = 0;
        for (int k = 0; k < SpectrumLearner::numBands; ++k)
        {
            if (db[(size_t) k] < -140.0f) continue;
            const double pw = std::pow (10.0, db[(size_t) k] / 10.0);
            tot += pw;
            if (SpectrumLearner::bandFreq (k) > 8000.0f) hiE += pw;
        }
        L.highFrac = tot > 0 ? (float) (hiE / tot) : 0.0f;
        double sub = 0, mid = 0;
        for (int k = 0; k < SpectrumLearner::numBands; ++k)
        {
            if (db[(size_t) k] < -140.0f) continue;
            const double pw = std::pow (10.0, db[(size_t) k] / 10.0), f = SpectrumLearner::bandFreq (k);
            if (f < 100.0) sub += pw; else if (f > 150.0 && f < 1500.0) mid += pw;
        }
        L.harmRatioDb = (sub > 0 && mid > 0) ? (float) (10.0 * std::log10 (mid / sub)) : (sub > 0 ? -40.0f : 0.0f);
    }
    {
        std::vector<float> nonSilent;
        for (float v : chunkDb) if (v > -100.0f) nonSilent.push_back (v);
        if (nonSilent.size() > 20)
        {
            std::nth_element (nonSilent.begin(), nonSilent.begin() + (long) (nonSilent.size() / 20), nonSilent.end());
            L.noiseFloorDb = nonSilent[nonSilent.size() / 20];
        }
    }

    const bool master = isMaster();
    const Genre g = effectiveGenre();
    Role r = (Role) (int) pRole->load();
    if (isVoice()) r = Role::Vocal;
    if (r == Role::Auto) r = (Role) nameRole.load();
    if (r == Role::Auto) r = (Role) L.detectedRole;

    if (master)
        L.gainDb = juce::jlimit (-24.0f, 24.0f, genreProfiles[(int) g].targetLufs - (float) lufs);
    else
        L.gainDb = juce::jlimit (-30.0f, 24.0f, trackTargetLufs (r, g) - (float) lufs);
    if (isVoice()) r = Role::Vocal;

    // Inclinacao espectral (regressao linear 100 Hz - 10 kHz)
    {
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
        for (int k = 0; k < SpectrumLearner::numBands; ++k)
        {
            const double f = SpectrumLearner::bandFreq (k);
            if (f < 100.0 || f > 10000.0 || db[(size_t) k] < -140.0f) continue;
            const double x = std::log2 (f), y = db[(size_t) k];
            sx += x; sy += y; sxx += x * x; sxy += x * y; ++n;
        }
        if (n > 4)
            L.tiltSlope = (float) ((n * sxy - sx * sy) / (n * sxx - sx * sx));
    }

    // EQ de referencia (master): compara o espectro medido com a curva-alvo do genero
    if (master)
    {
        double sm = 0, st = 0; int cnt = 0;
        for (int k = 0; k < SpectrumLearner::numBands; ++k)
        {
            const float f = SpectrumLearner::bandFreq (k);
            if (f < 100.0f || f > 10000.0f || db[(size_t) k] < -140.0f) continue;
            sm += db[(size_t) k]; st += targetCurveDb (g, f); ++cnt;
        }
        if (cnt > 4)
        {
            const float offM = (float) (sm / cnt), offT = (float) (st / cnt);
            for (int b = 0; b < 9; ++b)
            {
                float acc = 0; int nb = 0;
                for (int k = 0; k < SpectrumLearner::numBands; ++k)
                {
                    const float f = SpectrumLearner::bandFreq (k);
                    if (db[(size_t) k] < -140.0f || std::abs (std::log2 (f / masterEqFreqs[b])) > 0.5f) continue;
                    acc += (targetCurveDb (g, f) - offT) - (db[(size_t) k] - offM); ++nb;
                }
                L.eqGain[b] = nb > 0 ? juce::jlimit (-4.0f, 4.0f, 0.7f * acc / (float) nb) : 0.0f;
            }
        }
    }

    // Ressonancias: bandas que saltam mais de 3.5 dB acima da media de 1 oitava ao redor
    if (! master)
    {
        const bool lowRole = (r == Role::Kick || r == Role::Sub808 || r == Role::Bass);
        const float fMin = lowRole ? 100.0f : 150.0f, fMax = 8000.0f;
        struct Cand { int k; float ex; };
        std::array<Cand, SpectrumLearner::numBands> cands {};
        int nc = 0;
        for (int k = 3; k < SpectrumLearner::numBands - 3; ++k)
        {
            const float f = SpectrumLearner::bandFreq (k);
            if (f < fMin || f > fMax || db[(size_t) k] < -140.0f) continue;
            float s = 0; int m = 0;
            for (int j = k - 3; j <= k + 3; ++j)
                if (j != k && db[(size_t) j] > -140.0f) { s += db[(size_t) j]; ++m; }
            if (m < 4) continue;
            const float ex = db[(size_t) k] - s / (float) m;
            if (ex > 3.5f && db[(size_t) k] >= db[(size_t) k - 1] && db[(size_t) k] >= db[(size_t) k + 1])
                cands[(size_t) nc++] = { k, ex };
        }
        std::sort (cands.begin(), cands.begin() + nc, [] (const Cand& a, const Cand& b) { return a.ex > b.ex; });
        for (int i = 0; i < nc && L.numCuts < 3; ++i)
        {
            bool close = false;
            for (int j = 0; j < L.numCuts; ++j)
                if (std::abs (std::log2 (SpectrumLearner::bandFreq (cands[(size_t) i].k) / L.cutFreq[j])) < 0.5f) close = true;
            if (close) continue;
            L.cutFreq[L.numCuts] = SpectrumLearner::bandFreq (cands[(size_t) i].k);
            L.cutGain[L.numCuts] = -juce::jlimit (1.0f, 5.0f, (cands[(size_t) i].ex - 2.0f) * 0.8f);
            L.cutQ[L.numCuts] = 4.0f;
            ++L.numCuts;
        }
    }

    {
        const juce::SpinLock::ScopedLockType sl (learnedLock);
        learned = L;
    }
    learnedVersion.fetch_add (1);
    meterOut.resetIntegrated();
    chainDirty = true;
}

void AutoMixProcessor::updateConfig (int numCh)
{
    const bool master = isMaster();
    const Role r = effectiveRole();
    const Genre g = effectiveGenre();
    const int amt = (int) std::lround (pAmount->load());
    const juce::int64 key = (master ? 1 : 0) | (isVoice() ? ((juce::int64) 1 << 40) : 0) | ((juce::int64) (voiceVersion.load() & 0xffff) << 44) | ((juce::int64) r << 1) | ((juce::int64) g << 6) | ((juce::int64) amt << 11)
                           | ((juce::int64) numCh << 18) | ((juce::int64) (unsigned) learnedVersion.load() << 21);
    if (key == cfgKey) return;
    cfgKey = key;

    Learned L = learnedCopy();
    rp = roleProfiles[(int) r];
    gp = genreProfiles[(int) g];
    amount = (float) amt / 100.0f;

    if (! master)
    {
        const float target = trackTargetLufs (r, g);
        curTarget = target;
        if (rp.hpfHz > 0) { hpf1.highPass (sr, rp.hpfHz, 0.5412); hpf2.highPass (sr, rp.hpfHz, 1.3066); }
        else { hpf1.setIdentity(); hpf2.setIdentity(); }
        for (int i = 0; i < 3; ++i)
        {
            if (L.valid && i < L.numCuts) cuts[i].peak (sr, L.cutFreq[i], L.cutQ[i], L.cutGain[i] * amount);
            else cuts[i].setIdentity();
        }
        shelf.highShelf (sr, 6000.0, rp.highShelfDb * amount);
        monoSplit.setup (sr, gp.monoBelowHz);
        duckSplit.setup (sr, 150.0);
        kickDetSplit.setup (sr, 150.0);
        vocalDetHp.highPass (sr, 300.0);
        vocalDetLp.lowPass (sr, 3000.0);
        vocalDip.setIdentity();
        curDipDb = 0.0f;

        // ---- extras de rap/trap
        const bool rap = isRapGenre (g);
        rp.dipForVocal = rp.dipForVocal || (rap && (r == Role::Sub808 || r == Role::Hats));   // hats e harmonicos do 808 abrem espaco pra voz
        harmAmt = 0.0f;
        if (r == Role::Sub808 || (rap && r == Role::Bass))
        {
            float base = 0.2f;
            if (g == Genre::TrapExp) base = 0.55f; else if (g == Genre::Trap) base = 0.4f;
            else if (g == Genre::Phonk) base = 0.75f; else if (g == Genre::FunkBR) base = 0.6f;
            // 808 "puro" (quase so seno) precisa de mais harmonicos; 808 ja sujo, de menos
            const float need = L.valid ? juce::jlimit (0.2f, 1.3f, (-6.0f - L.harmRatioDb) / 14.0f) : 0.8f;
            harmAmt = base * need * amount;
            harmDrive = 2.5f + 3.0f * base;
        }
        harmHp1.highPass (sr, 150.0, 0.5412); harmHp2.highPass (sr, 150.0, 1.3066);

        const bool isVoxRole = (r == Role::Vocal || r == Role::BackVox);
        if (rap && isVoxRole) presence.peak (sr, 3800.0, 1.0, (r == Role::Vocal ? 2.0 : 1.0) * amount);
        else presence.setIdentity();
        vocSatMix = (rap && isVoxRole) ? 0.22f * amount : 0.0f;
        slapMix = 0.0f;
        if (rap && isVoxRole)
        {
            // slapback curto: voz "dentro" do beat sem lavar com reverb
            double ms = r == Role::Vocal ? 105.0 : 150.0;
            if (hostBpm > 40.0 && r == Role::BackVox) ms = 30000.0 / hostBpm;        // colcheia
            slapSamples = juce::jlimit (1, (int) dly[0].size() - 2, (int) (ms * 0.001 * sr));
            slapOffsetR = (int) (0.007 * sr);
            slapMix = dbToGain (r == Role::Vocal ? -17.0f : -12.0f) * amount;
            slapHp.highPass (sr, 300.0); slapLp.lowPass (sr, 4500.0);
        }
        if (rap && r == Role::Vocal && rp.hpfHz < 100.0f) { hpf1.highPass (sr, 100.0, 0.5412); hpf2.highPass (sr, 100.0, 1.3066); }

        tameDepth = tameDepthFor (r, g) * amount;
        { float lo, hi; tameRangeFor (r, lo, hi); tamer.setRange (lo, hi); tamer.setDepth (tameDepth); }
        if (isVoice())
        {
            const auto vs = voiceSettings();
            voice.set (vs, hostBpm, amount);
            curTarget = target + vs.levelDb;
            rp.publishVocal = true;
            presence.setIdentity(); vocSatMix = 0.0f; slapMix = 0.0f; harmAmt = 0.0f;   // a cadeia de voz cuida disso
        }

        const bool transient = (r == Role::Kick || r == Role::Snare || r == Role::Perc || r == Role::Hats);
        const float thr = target + (transient ? 9.0f : 5.0f);
        comp.set (thr, 1.0f + (rp.compRatio - 1.0f) * amount, rp.compAttackMs, rp.compReleaseMs);
    }
    else
    {
        tameDepth = 0.0f;
        curTarget = gp.targetLufs;
        // EQ de referencia (substitui a correcao simples de inclinacao)
        mLow.setIdentity(); mHigh.setIdentity();
        for (int b = 0; b < 9; ++b)
        {
            const float gdb = L.valid ? L.eqGain[b] * amount : 0.0f;
            if (std::abs (gdb) < 0.05f) mEq[b].setIdentity();
            else mEq[b].peak (sr, masterEqFreqs[b], 1.1, gdb);
        }
        // multibanda: sub firme, medios suaves, agudos domados
        mband.setBand (0, { 1.0f + 1.5f * amount, 2.0f, 25.0f, 160.0f });
        mband.setBand (1, { 1.0f + 0.6f * amount, 3.0f, 15.0f, 120.0f });
        mband.setBand (2, { 1.0f + 1.2f * amount, 2.0f, 3.0f, 70.0f });
        // harmonicos do sub so a partir da banda grave da mix (sub continua limpo)
        mSubSplit.setup (sr, 120.0);
        mHarmHp1.highPass (sr, 150.0, 0.5412); mHarmHp2.highPass (sr, 150.0, 1.3066);
        float hb = 0.0f;
        if (g == Genre::TrapExp) hb = 0.3f; else if (g == Genre::Trap) hb = 0.25f;
        else if (g == Genre::Phonk) hb = 0.4f; else if (g == Genre::FunkBR) hb = 0.35f;
        mHarmAmt = hb * amount;
        // agudos do lado: abre se a mix estiver estreita, fecha se estiver larga demais
        float sideDb = 0.0f;
        if (L.valid) sideDb = L.corr > 0.85f ? 2.0f : (L.corr < 0.2f ? -2.0f : 0.0f);
        mSideHi.highShelf (sr, 4000.0, sideDb * amount);
        // EQ inteligente no master: so os agudos asperos, leve
        mTameDepth = (g == Genre::LoFi ? 0.15f : 0.3f) * amount;
        mTamer.setRange (2500.0f, 14000.0f);
        mTamer.setDepth (mTameDepth);
        if (gp.lowpassHz > 0) mLp.lowPass (sr, gp.lowpassHz); else mLp.setIdentity();
        mMono.setup (sr, gp.monoBelowHz);
        glue.set (gp.targetLufs + 1.5f, 1.0f + 1.0f * amount, 30.0f, 200.0f, 6.0f);
        mCeil = dbToGain (gp.ceilingDbtp);
        limiter.setCeiling (mCeil * dbToGain (-0.35f));
        const float headDb = 6.0f - 5.0f * gp.clipAmount * amount;
        mClipT = mCeil * dbToGain (headDb);
    }
}

void AutoMixProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = std::min (2, buffer.getNumChannels());
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (n == 0 || numCh == 0) return;

    auto& bus = SharedBus::get();
    const bool master = isMaster();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm()) hostBpm = *bpm;

    // genero efetivo
    const int gsel = (int) pGenre->load();
    Genre g = (Genre) gsel;
    if (gsel == 0) g = master ? Genre::Techno : (Genre) juce::jlimit (1, (int) Genre::Count - 1, bus.masterGenre.load());
    if (master && gsel != 0) bus.masterGenre = gsel;
    effGenre = (int) g;

    // instrumento efetivo
    int r = (int) pRole->load();
    if (isVoice()) r = (int) Role::Vocal;
    if (r == 0) r = nameRole.load();
    if (r == 0) { const juce::SpinLock::ScopedLockType sl (learnedLock); r = learned.detectedRole; }
    if (r == 0) r = (int) Role::Other;
    effRole = r;

    if (slotIndex >= 0)
    {
        bus.slot (slotIndex).role = r;
        bus.slot (slotIndex).isMaster = master ? 1 : 0;
    }

    // aprendizado global
    const int learnOn = bus.learning.load();
    const int gen = bus.learnGeneration.load();
    if (learnOn && (! amLearning || gen != lastGeneration)) startLearn();
    else if (! learnOn && amLearning) finishLearn();
    lastGeneration = gen;

    // se instrumento/genero/modo/aprendizado mudarem, a cadeia de plugins e refeita
    {
        const bool ext = pExternal->load() > 0.5f;
        const bool seq = pSmartEq->load() > 0.5f;
        const juce::int64 ck = (master ? 1 : 0) | ((juce::int64) r << 1) | ((juce::int64) g << 6) | ((juce::int64) (ext ? 1 : 0) << 11)
                             | ((juce::int64) (seq ? 1 : 0) << 12) | ((juce::int64) (unsigned) (learnedVersion.load() & 0xffff) << 13)
                             | ((juce::int64) (voiceVersion.load() & 0xffff) << 30) | ((juce::int64) effectiveKey() << 46) | (isVoice() ? ((juce::int64) 1 << 52) : 0)
                             | ((juce::int64) (stableShift.load() & 15) << 53);
        if (ck != chainKey) { chainKey = ck; chainDirty = true; }
    }
    if (wantMeterReset.exchange (false)) meterOut.resetIntegrated();

    updateConfig (numCh);

    const int wantLatency = (master ? masterLatency : 0) + chainLatency.load() + (internalTamerActive() ? tamer.latency() : 0)
                          + (masterTamerActive() ? mTamer.latency() : 0) + (isVoice() && pitchActive() ? shifter.latency() : 0);
    if (getLatencySamples() != wantLatency) setLatencySamples (wantLatency);

    if (amLearning)
    {
        const float* L = buffer.getReadPointer (0);
        const float* R = buffer.getReadPointer (numCh > 1 ? 1 : 0);
        for (int i = 0; i < n; ++i)
        {
            meterIn.push (L[i], R[i], numCh > 1);
            learnPeak = std::max (learnPeak, std::max (std::fabs (L[i]), std::fabs (R[i])));
            sLL += (double) L[i] * L[i]; sRR += (double) R[i] * R[i]; sLR += (double) L[i] * R[i];
            const float mo = 0.5f * (L[i] + R[i]);
            chunkAcc += mo * mo;
            if (++chunkCount >= chunkLen)
            {
                if (chunkDb.size() < chunkDb.capacity()) chunkDb.push_back (10.0f * std::log10 (chunkAcc / chunkCount + 1.0e-20f));
                chunkAcc = 0; chunkCount = 0;
            }
            if (spectrum.push (0.5f * (L[i] + R[i])))
            {
                spectrum.takeFrame (fftBuf.data());
                fft->performFrequencyOnlyForwardTransform (fftBuf.data(), true);
                spectrum.accumulate (fftBuf.data());
            }
        }
    }

    if (pActive->load() < 0.5f)
    {
        if (slotIndex >= 0) { bus.slot (slotIndex).kickEnv = 0.0f; bus.slot (slotIndex).vocalEnv = 0.0f; }
        dispGr = 0.0f; dispDuck = 0.0f;
        dispPeak = buffer.getMagnitude (0, n);
        return;
    }

    if (master) processMaster (buffer);
    else if (isVoice()) processVoice (buffer);
    else        processTrack (buffer);
    dispPeak = buffer.getMagnitude (0, n);
}

void AutoMixProcessor::processTrack (juce::AudioBuffer<float>& buffer)
{
    auto& bus = SharedBus::get();
    const int n = buffer.getNumSamples();
    const bool stereo = buffer.getNumChannels() > 1;
    float* L = buffer.getWritePointer (0);
    float* R = stereo ? buffer.getWritePointer (1) : nullptr;

    Learned Lc = learnedCopy();
    // ganho aprendido entra antes da cadeia; calibracao e ajuste manual entram depois
    // (assim o compressor nao "engole" a correcao de volume)
    const float targetGain = dbToGain (Lc.valid ? Lc.gainDb : 0.0f);
    const float targetPost = dbToGain ((Lc.valid ? Lc.calibTrimDb : 0.0f) + pTrim->load());

    const bool doDuck = rp.duckByKick && gp.duckDepthDb > 0.0f && amount > 0.0f;
    const float kickAct = doDuck ? bus.maxKickEnv (slotIndex) : 0.0f;
    const float depth = gp.duckDepthDb * amount;

    if (rp.dipForVocal)
    {
        const float act = bus.maxVocalEnv (slotIndex);
        const float tgt = (isRapGenre (effectiveGenre()) ? -4.0f : -3.0f) * amount * act;
        const float nd = curDipDb + 0.3f * (tgt - curDipDb);
        if (std::fabs (nd - curDipDb) > 0.02f || dipCounter++ == 0) { curDipDb = nd; vocalDip.peak (sr, 2500.0, 0.9, curDipDb); }
    }

    float maxGr = 0.0f, maxDuck = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        smoothGain = targetGain + 0.9995f * (smoothGain - targetGain);
        float l = L[i] * smoothGain;
        float r = stereo ? R[i] * smoothGain : l;
        const float mono = 0.5f * (l + r);

        if (rp.publishKick)
        {
            float lo, hi; kickDetSplit.split (mono, 0, lo, hi);
            const float e = kickEnv.process (std::fabs (lo));
            kickPeak = std::max (e, kickPeak * 0.999995f);
        }
        if (rp.publishVocal)
            vocalEnv.process (std::fabs (vocalDetLp.process (vocalDetHp.process (mono, 0), 0)));

        const int nch = stereo ? 2 : 1;
        float* s[2] = { &l, &r };
        for (int c = 0; c < nch; ++c)
        {
            float x = *s[c];
            x = hpf2.process (hpf1.process (x, c), c);
            x = cuts[2].process (cuts[1].process (cuts[0].process (x, c), c), c);
            x = shelf.process (x, c);
            x = presence.process (x, c);
            if (harmAmt > 0.0f)
            {
                // harmonicos so acima de 150 Hz: o sub continua limpo.
                // A saturacao e normalizada pelo envelope, entao os harmonicos acompanham o volume do 808.
                if (c == 0) harmEnv = std::max (std::fabs (x), harmEnv * harmRel);
                const float ref = std::max (harmEnv, 1.0e-4f);
                const float sat = std::tanh (harmDrive * x / ref) / std::tanh (harmDrive) * ref;
                x += 2.2f * harmAmt * harmHp2.process (harmHp1.process (sat, c), c);
            }
            if (vocSatMix > 0.0f) x += vocSatMix * (std::tanh (2.5f * x) / 2.5f - x) * 2.0f;
            if (rp.dipForVocal) x = vocalDip.process (x, c);
            *s[c] = x;
        }
        if (! stereo) r = l;

        if (rp.monoLow && stereo)
        {
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
            float slo, shi; monoSplit.split (sd, 0, slo, shi);
            l = m + shi; r = m - shi;
        }

        const float cg = comp.gainFor (std::max (std::fabs (l), std::fabs (r)));
        l *= cg; r *= cg;
        maxGr = std::max (maxGr, comp.lastGr);

        if (slapMix > 0.0f)
        {
            const int N = (int) dly[0].size();
            const float in = 0.5f * (l + r);
            dly[0][(size_t) dlyPos] = in;
            const float wl = dly[0][(size_t) ((dlyPos - slapSamples + N) % N)];
            const float wr = dly[0][(size_t) ((dlyPos - slapSamples - slapOffsetR + 2 * N) % N)];
            const float fl = slapLp.process (slapHp.process (wl, 0), 0);
            const float fr = stereo ? slapLp.process (slapHp.process (wr, 1), 1) : fl;
            l += slapMix * fl; r += slapMix * fr;
            dlyPos = (dlyPos + 1) % N;
        }

        if (doDuck)
        {
            const float a = duckSmooth.process (kickAct);
            const float dDb = depth * a;
            const float dg = dbToGain (-dDb);
            maxDuck = std::max (maxDuck, dDb);
            float lo, hi;
            duckSplit.split (l, 0, lo, hi); l = lo * dg + hi;
            if (stereo) { duckSplit.split (r, 1, lo, hi); r = lo * dg + hi; }
        }

        L[i] = l;
        if (stereo) R[i] = r;
    }

    // EQ inteligente interno (quando o soothe2 nao esta na cadeia)
    if (internalTamerActive())
    {
        tamer.process (L, R, n);
        dispTame = tamer.lastReductionDb;
    }
    else dispTame = 0.0f;

    // plugins do usuario (depois da cadeia interna, antes do volume final)
    runChain (buffer);

    for (int i = 0; i < n; ++i)
    {
        smoothPost = targetPost + 0.9995f * (smoothPost - targetPost);
        L[i] *= smoothPost;
        if (stereo) R[i] *= smoothPost;
        meterOut.push (L[i], stereo ? R[i] : L[i], stereo);
    }

    // publica atividade para as outras instancias
    if (slotIndex >= 0)
    {
        const float rel = kickPeak > 1.0e-4f ? kickEnv.v / kickPeak : 0.0f;
        bus.slot (slotIndex).kickEnv = rp.publishKick ? juce::jlimit (0.0f, 1.0f, (rel - 0.35f) / 0.5f) : 0.0f;
        if (rp.publishVocal)
        {
            const float edb = gainToDb (vocalEnv.v);
            vocalPeakDb = std::max (edb, vocalPeakDb - 0.5f * (float) n / (float) sr);
            bus.slot (slotIndex).vocalEnv = juce::jlimit (0.0f, 1.0f, (edb - (vocalPeakDb - 20.0f)) / 14.0f);
        }
        else bus.slot (slotIndex).vocalEnv = 0.0f;
    }

    // calibracao fina: depois de aprender, mede a saida por ~6 s de audio ativo e corrige o volume
    if (Lc.valid && ! Lc.calibDone && meterOut.activeBlocks() >= 60)
    {
        const double out = meterOut.integratedLufs();
        {
            const juce::SpinLock::ScopedLockType sl (learnedLock);
            if (out > -70.0) learned.calibTrimDb += juce::jlimit (-6.0f, 6.0f, curTarget.load() - (float) out);
            learned.calibDone = true;
        }
        meterOut.resetIntegrated();
    }

    dispGr = maxGr;
    dispDuck = maxDuck;
    dispShort = (float) meterOut.shortTermLufs();
    if (++dispCounter % 20 == 0) dispIntegrated = (float) meterOut.integratedLufs();
}

void AutoMixProcessor::processVoice (juce::AudioBuffer<float>& buffer)
{
    auto& bus = SharedBus::get();
    const int n = buffer.getNumSamples();
    const bool stereo = buffer.getNumChannels() > 1;
    float* L = buffer.getWritePointer (0);
    float* R = stereo ? buffer.getWritePointer (1) : nullptr;

    // afinacao/limpeza (plugins seus) primeiro: o Auto-Tune precisa da voz crua
    runChain (buffer);

    // pitch/formante depois da afinacao (o Auto-Tune ja recebe o tom compensado)
    {
        const bool act = pitchActive();
        if (act && ! shifterWasActive) shifter.reset();
        shifterWasActive = act;
        if (act) shifter.process (L, R, n, pitchSt(), formantSt());
    }

    Learned Lc = learnedCopy();
    const float targetGain = dbToGain (Lc.valid ? Lc.gainDb : 0.0f);
    const float targetPost = dbToGain ((Lc.valid ? Lc.calibTrimDb : 0.0f) + pTrim->load());
    for (int i = 0; i < n; ++i)
    {
        smoothGain = targetGain + 0.9995f * (smoothGain - targetGain);
        L[i] *= smoothGain;
        if (stereo) R[i] *= smoothGain;
        const float mono = stereo ? 0.5f * (L[i] + R[i]) : L[i];
        vocalEnv.process (std::fabs (vocalDetLp.process (vocalDetHp.process (mono, 0), 0)));
    }

    voice.process (L, R, n);

    if (internalTamerActive()) { tamer.process (L, R, n); dispTame = tamer.lastReductionDb; }
    else dispTame = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        smoothPost = targetPost + 0.9995f * (smoothPost - targetPost);
        L[i] *= smoothPost;
        if (stereo) R[i] *= smoothPost;
        meterOut.push (L[i], stereo ? R[i] : L[i], stereo);
    }

    // avisa os outros canais que a voz esta cantando (eles abrem espaco em 1.5-5 kHz)
    if (slotIndex >= 0)
    {
        const float edb = gainToDb (vocalEnv.v);
        vocalPeakDb = std::max (edb, vocalPeakDb - 0.5f * (float) n / (float) sr);
        bus.slot (slotIndex).vocalEnv = juce::jlimit (0.0f, 1.0f, (edb - (vocalPeakDb - 20.0f)) / 14.0f);
        bus.slot (slotIndex).kickEnv = 0.0f;
    }

    if (Lc.valid && ! Lc.calibDone && meterOut.activeBlocks() >= 60)
    {
        const double out = meterOut.integratedLufs();
        {
            const juce::SpinLock::ScopedLockType sl (learnedLock);
            if (out > -70.0) learned.calibTrimDb += juce::jlimit (-8.0f, 8.0f, curTarget.load() - (float) out);
            learned.calibDone = true;
        }
        meterOut.resetIntegrated();
    }

    dispGr = voice.deessDb;
    dispDuck = 0.0f;
    dispShort = (float) meterOut.shortTermLufs();
    if (++dispCounter % 20 == 0) dispIntegrated = (float) meterOut.integratedLufs();
}

VoiceSettings AutoMixProcessor::voiceSettings() const
{
    const juce::SpinLock::ScopedLockType sl (voiceLock);
    return voiceSet;
}

juce::String AutoMixProcessor::voiceReply() const
{
    const juce::SpinLock::ScopedLockType sl (voiceLock);
    return voiceReplyText;
}

float AutoMixProcessor::pitchSt() const   { return pPitch->load(); }
float AutoMixProcessor::formantSt() const { return pFormant->load(); }
bool AutoMixProcessor::pitchActive() const { return std::fabs (pPitch->load()) >= 0.05f || std::fabs (pFormant->load()) >= 0.05f; }

int AutoMixProcessor::tuneKey() const
{
    // a voz sai do Auto-Tune e depois sobe/desce N semitons: afina no tom N abaixo para cair no tom da musica
    const int k = effectiveKey();
    const int sh = isVoice() ? stableShift.load() : 0;
    if (k <= 0 || sh == 0) return k;
    const int pc = (k - 1) % 12, minor = (k - 1) / 12;
    return 1 + ((pc - sh) % 12 + 12) % 12 + 12 * minor;
}

int AutoMixProcessor::effectiveKey() const
{
    const int k = (int) std::lround (pKey->load());
    if (k > 0) return k;
    const juce::SpinLock::ScopedLockType sl (learnedLock);
    return learned.detectedKey;
}

juce::String AutoMixProcessor::applyVoiceText (const juce::String& text)
{
    const auto res = applyVoiceCommand (text.toStdString(), voiceSettings(), effectiveGenre(), pitchSt(), formantSt());
    juce::String reply;
    if (res.changes.empty())
        reply = "Nao entendi. Tenta: estilo yurichan, plugg, pitch +3, sobe um tom, formante -2, voz de esquilo, mais brilho, autotune forte, reverb de igreja, em la menor...";
    else
    {
        reply = "Feito: ";
        for (size_t i = 0; i < res.changes.size(); ++i) reply << (i ? ", " : "") << juce::String (res.changes[i]);
        reply << ".";
    }
    {
        const juce::SpinLock::ScopedLockType sl (voiceLock);
        voiceSet = res.settings;
        voiceCmd = text;
        voiceReplyText = reply;
    }
    if (res.keyIndex >= 0)
        if (auto* p = apvts.getParameter ("key")) p->setValueNotifyingHost (p->convertTo0to1 ((float) res.keyIndex));
    if (! std::isnan (res.pitch))
        if (auto* p = apvts.getParameter ("pitch")) p->setValueNotifyingHost (p->convertTo0to1 (res.pitch));
    if (! std::isnan (res.formant))
        if (auto* p = apvts.getParameter ("formant")) p->setValueNotifyingHost (p->convertTo0to1 (res.formant));
    if (! std::isnan (res.pitch)) { stableShift = (((int) std::lround (res.pitch)) % 12 + 12) % 12; shiftCandidate = stableShift; shiftTicks = 0; }
    voiceVersion.fetch_add (1);
    chainDirty = true;
    return reply;
}

void AutoMixProcessor::processMaster (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    const int nch = std::min (2, buffer.getNumChannels());
    const bool stereo = nch > 1;
    float* L = buffer.getWritePointer (0);
    float* R = stereo ? buffer.getWritePointer (1) : nullptr;

    Learned Lc = learnedCopy();
    const float gainDb = (Lc.valid ? Lc.gainDb + Lc.calibTrimDb : 0.0f) + pTrim->load();
    const float targetGain = dbToGain (gainDb);

    for (int i = 0; i < n; ++i)
    {
        smoothGain = targetGain + 0.9995f * (smoothGain - targetGain);
        float l = L[i] * smoothGain;
        float r = stereo ? R[i] * smoothGain : l;

        for (int b = 0; b < 9; ++b) { l = mEq[b].process (l, 0); if (stereo) r = mEq[b].process (r, 1); }
        l = mLp.process (l, 0);
        if (stereo) r = mLp.process (r, 1);
        else r = l;

        // harmonicos do 808 a partir da banda grave (mono)
        if (mHarmAmt > 0.0f)
        {
            float lo, hi;
            mSubSplit.split (0.5f * (l + r), 0, lo, hi);
            mHarmEnv = std::max (std::fabs (lo), mHarmEnv * harmRel);
            const float ref = std::max (mHarmEnv, 1.0e-4f);
            const float sat = std::tanh (3.0f * lo / ref) / std::tanh (3.0f) * ref;
            const float h = 2.2f * mHarmAmt * mHarmHp2.process (mHarmHp1.process (sat, 0), 0);
            l += h; r += h;
        }

        mband.process (l, r, stereo);

        if (stereo)
        {
            const float m = 0.5f * (l + r);
            float sd = 0.5f * (l - r);
            float slo, shi; mMono.split (sd, 0, slo, shi);
            sd = mSideHi.process (shi, 0);
            l = m + sd; r = m - sd;
        }

        const float rms = std::sqrt (std::max (0.0f, glueRms.process (0.5f * (l * l + r * r))));
        const float cg = glue.gainFor (rms);
        L[i] = l * cg;
        if (stereo) R[i] = r * cg;
    }

    if (masterTamerActive()) { mTamer.process (L, R, n); dispTame = mTamer.lastReductionDb; }
    else dispTame = 0.0f;

    runChain (buffer);

    // clipper + limiter em 4x oversampling (aproxima true peak)
    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    float frame[2];
    float minG = 1.0f;
    for (size_t j = 0; j < up.getNumSamples(); ++j)
    {
        for (int c = 0; c < nch; ++c) frame[c] = softClip (up.getSample (c, (int) j), mClipT);
        limiter.process (frame);
        minG = std::min (minG, limiter.lastGain);
        for (int c = 0; c < nch; ++c) up.setSample (c, (int) j, frame[c]);
    }
    oversampler->processSamplesDown (block);

    // true peak: mede os picos entre amostras e segura no teto
    tpLimiter.setCeiling (mCeil * dbToGain (-0.1f));
    if (n <= tpBuf.getNumSamples())
    {
        for (int c = 0; c < nch; ++c) tpBuf.copyFrom (c, 0, buffer, c, 0, n);
        juce::dsp::AudioBlock<float> tb (tpBuf.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
        auto upd = tpOs->processSamplesUp (tb);
        for (int i = 0; i < n; ++i)
        {
            float pk = 0.0f;
            for (int c = 0; c < nch; ++c)
                for (int k = 0; k < 4; ++k) pk = std::max (pk, std::fabs (upd.getSample (c, i * 4 + k)));
            float fr[2] = { L[i], stereo ? R[i] : L[i] };
            tpLimiter.processWithPeak (fr, pk);
            L[i] = fr[0];
            if (stereo) R[i] = fr[1];
        }
        tpOs->processSamplesDown (tb);   // mantem o estado do filtro coerente
    }

    for (int i = 0; i < n; ++i)
    {
        L[i] = juce::jlimit (-mCeil, mCeil, L[i]);
        if (stereo) R[i] = juce::jlimit (-mCeil, mCeil, R[i]);
        meterOut.push (L[i], stereo ? R[i] : L[i], stereo);
    }

    // calibracao fina: mede ~8 s de audio ativo, corrige e repete (ate 6 passos).
    // O limiter faz a saida subir menos que o ganho, entao o passo usa a inclinacao medida.
    if (Lc.valid && ! Lc.calibDone && meterOut.activeBlocks() >= 80)
    {
        const double out = meterOut.integratedLufs();
        {
            const juce::SpinLock::ScopedLockType sl (learnedLock);
            const float delta = curTarget.load() - (float) out;
            if (out < -70.0 || std::fabs (delta) < 0.3f) learned.calibDone = true;
            else
            {
                float slope = 1.0f;
                if (learned.calibIter > 0 && std::fabs (learned.calibTrimDb - prevCalibTrim) > 0.05f)
                    slope = juce::jlimit (0.25f, 1.0f, ((float) out - prevCalibOut) / (learned.calibTrimDb - prevCalibTrim));
                prevCalibTrim = learned.calibTrimDb;
                prevCalibOut = (float) out;
                learned.calibTrimDb = juce::jlimit (-12.0f, 20.0f, learned.calibTrimDb + juce::jlimit (-8.0f, 8.0f, delta / slope));
                if (++learned.calibIter >= 8) learned.calibDone = true;
            }
        }
        meterOut.resetIntegrated();
    }

    dispGr = glue.lastGr - gainToDb (minG) + std::max ({ mband.grDb[0], mband.grDb[1], mband.grDb[2] });
    dispDuck = 0.0f;
    dispShort = (float) meterOut.shortTermLufs();
    if (++dispCounter % 20 == 0) dispIntegrated = (float) meterOut.integratedLufs();
}

// ------------------------------------------------------------------ plugins do usuario
Analysis AutoMixProcessor::analysisFrom (const Learned& L)
{
    Analysis a;
    a.valid = L.valid; a.lufs = L.inputLufs; a.crest = L.crest; a.dynFrac = L.dynFrac; a.tilt = L.tiltSlope;
    a.highFrac = L.highFrac; a.corr = L.corr; a.noiseFloorDb = L.noiseFloorDb;
    return a;
}

bool AutoMixProcessor::masterTamerActive() const
{
    return isMaster() && pSmartEq->load() > 0.5f && mTameDepth > 0.0f;
}

bool AutoMixProcessor::internalTamerActive() const
{
    return ! isMaster() && pSmartEq->load() > 0.5f && tameDepth > 0.0f
           && ! (chainHasTamer.load() && pExternal->load() > 0.5f && ! chainFailed.load());
}

void AutoMixProcessor::runChain (juce::AudioBuffer<float>& buffer)
{
    if (pExternal->load() < 0.5f || chainFailed.load()) return;
    const juce::SpinLock::ScopedTryLockType sl (chainLock);
    if (! sl.isLocked() || chain == nullptr || chain->plugins.empty()) return;
    const int n = buffer.getNumSamples(), nch = std::min (2, buffer.getNumChannels());
    if (n > scratch.getNumSamples()) return;

    float inPeak = 0.0f;
    for (int c = 0; c < nch; ++c) { scratch.copyFrom (c, 0, buffer, c, 0, n); inPeak = std::max (inPeak, buffer.getMagnitude (c, 0, n)); }
    for (auto& pl : chain->plugins)
    {
        emptyMidi.clear();
        pl->processBlock (buffer, emptyMidi);
    }

    // seguranca: se algum plugin explodir o sinal (NaN ou +18 dB de uma vez acima de 0 dBFS),
    // desliga a cadeia e devolve o audio de antes
    const float limit = std::max (inPeak * 8.0f, 1.5f);
    bool bad = false;
    for (int c = 0; c < nch && ! bad; ++c)
    {
        const float* d = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (d[i]) || std::fabs (d[i]) > limit) { bad = true; break; }
    }
    if (bad)
    {
        for (int c = 0; c < nch; ++c) buffer.copyFrom (c, 0, scratch, c, 0, n);
        chainFailed = true;
    }
}

void AutoMixProcessor::installChain (std::unique_ptr<HostedChain> c)
{
    const int lat = c != nullptr ? c->latency : 0;
    bool hasTamer = false;
    if (c != nullptr)
        for (auto& lb : c->labels) if (lb.contains (fnName (Fn::Tame))) hasTamer = true;
    chainHasTamer = hasTamer;
    {
        const juce::SpinLock::ScopedLockType sl (chainLock);
        std::swap (chain, c);
    }
    chainFailed = false;
    chainLatency = lat;
    {
        const juce::SpinLock::ScopedLockType sl (learnedLock);
        if (learned.valid) { learned.calibDone = false; learned.calibIter = 0; }
    }
    prevCalibTrim = 0.0f; prevCalibOut = 0.0f;
    wantMeterReset = true;
    // 'c' agora tem a cadeia antiga: e destruida aqui, no message thread
}

void AutoMixProcessor::setChainForTest (std::unique_ptr<HostedChain> c)
{
    if (c != nullptr)
        for (auto& pl : c->plugins) pl->prepareToPlay (sr, maxBlock);
    installChain (std::move (c));
}

juce::String AutoMixProcessor::chainInfo() const
{
    const juce::SpinLock::ScopedLockType sl (chainTextLock);
    return chainFailed.load() ? juce::String ("Plugins desligados: um deles gerou audio invalido.") : chainText;
}

void AutoMixProcessor::timerCallback()
{
    // o tom do Auto-Tune segue o pitch so depois que o knob para (~1 s), para nao recarregar a cadeia a cada passo
    {
        const float p = pPitch->load();
        const bool integer = std::fabs (p - std::round (p)) < 0.05f;
        const int c = integer ? (((int) std::lround (p)) % 12 + 12) % 12 : 0;
        if (c != shiftCandidate) { shiftCandidate = c; shiftTicks = 0; }
        else if (c != stableShift.load() && ++shiftTicks >= 3) stableShift = c;
    }
    if (chainDirty.exchange (false))
        rebuildChainNow();
}

static juce::File reportFile (const juce::String& track, bool master)
{
    auto nm = master ? juce::String ("MASTER") : (track.isNotEmpty() ? track : juce::String ("faixa"));
    nm = juce::File::createLegalFileName (nm).replaceCharacter (' ', '_');
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
              .getChildFile ("AutoMix Underground").getChildFile ("relatorio_" + nm + ".txt");
}

void AutoMixProcessor::rebuildChainNow()
{
    const bool master = isMaster();
    const Role r = effectiveRole();
    const Genre g = effectiveGenre();
    const Learned L = learnedCopy();
    const Analysis a = analysisFrom (L);
    const float amt = pAmount->load() / 100.0f;

    std::vector<Need> needs;
    if (pExternal->load() > 0.5f)
        needs = master ? decideMaster (g, a, tiltTargetBands (genreProfiles[(int) g]))
              : isVoice() ? decideVoice (a, voiceSettings(), pSmartEq->load() > 0.5f ? tameDepthFor (Role::Vocal, g) : 0.0f)
                          : decideChain (r, g, a, pSmartEq->load() > 0.5f ? tameDepthFor (r, g) : 0.0f);

    if (needs.empty())
    {
        {
            const juce::SpinLock::ScopedLockType sl (chainTextLock);
            chainText = pExternal->load() > 0.5f ? (L.valid ? "Nenhum plugin extra necessario." : "") : "Meus plugins: desligado.";
        }
        installChain (nullptr);
        return;
    }

   #if JUCE_PLUGINHOST_VST3
    juce::AudioPluginFormatManager fm;
    auto* vst3 = new juce::VST3PluginFormat();
    fm.addFormat (vst3);
    const auto files = vst3->searchPathsForPlugins (vst3->getDefaultLocationsToSearch(), true, false);

    auto newChain = std::make_unique<HostedChain>();
    juce::String log, report;
    report << "AutoMix Underground - relatorio de plugins\n";
    report << "Instrumento: " << roleNames[(int) r] << " | Genero: " << genreNames[(int) g] << (master ? " | MASTER" : "") << "\n";
    report << "Analise: crest " << juce::String (a.crest, 1) << " dB, agudos " << juce::String (a.highFrac * 100.0f, 1)
           << "%, correlacao " << juce::String (a.corr, 2) << ", piso " << juce::String (a.noiseFloorDb, 1) << " dB\n\n";
    report << "VST3 encontrados:\n";
    for (auto& f : files) report << "  " << f << "\n";
    report << "\n";

    const float thr = curTarget.load() + 4.0f;
    for (const auto& need : needs)
    {
        auto book = recipeBook (juce::jlimit (0.0f, 1.0f, need.amount * amt), thr, tuneKey(), voiceSettings().tuneSpeed);
        std::stable_sort (book.begin(), book.end(), [] (const Recipe& x, const Recipe& y) { return x.priority > y.priority; });
        bool done = false;
        for (const auto& rc : book)
        {
            if (rc.fn != need.fn || done) continue;
            juce::String path;
            for (auto& f : files)
            {
                const auto nm = juce::File (f).getFileName().toLowerCase();
                if (nm.contains ("automix")) continue;
                for (const auto& h : rc.fileHints) if (nm.contains (juce::String (h))) { path = f; break; }
                if (path.isNotEmpty()) break;
            }
            if (path.isEmpty()) continue;

            juce::OwnedArray<juce::PluginDescription> types;
            vst3->findAllTypesForFile (types, path);
            const juce::PluginDescription* desc = nullptr;
            for (auto* t : types) if (! t->isInstrument) { desc = t; break; }
            if (desc == nullptr) continue;

            juce::String err;
            auto inst = fm.createPluginInstance (*desc, sr, maxBlock, err);
            if (inst == nullptr) { report << rc.label << ": erro ao abrir (" << err << ")\n"; continue; }

            inst->disableNonMainBuses();
            auto layout = inst->getBusesLayout();
            if (layout.inputBuses.size() > 0)  layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            inst->setBusesLayout (layout);
            if (inst->getTotalNumInputChannels() > 2 || inst->getTotalNumOutputChannels() != 2)
            { report << rc.label << ": canais incompativeis\n"; continue; }

            report << rc.label << " (" << fnName (need.fn) << ") - parametros:\n";
            for (auto* prm : inst->getParameters())
                report << "    [" << prm->getParameterIndex() << "] " << prm->getName (64) << " = " << prm->getCurrentValueAsText() << " " << prm->getLabel() << "\n";

            juce::String rlog;
            if (! applyRecipe (*inst, rc, rlog)) { report << rlog << "  -> receita nao casou, pulando\n"; continue; }
            report << "  ajustes:\n" << rlog << "\n";

            inst->prepareToPlay (sr, maxBlock);
            newChain->latency += inst->getLatencySamples();
            newChain->labels.add (juce::String (rc.label) + " (" + fnName (need.fn) + ")");
            newChain->plugins.push_back (std::move (inst));
            done = true;
        }
        if (! done) report << "Nenhum plugin seu serviu para: " << fnName (need.fn) << "\n";
    }

    auto rf = reportFile (trackName(), master);
    rf.getParentDirectory().createDirectory();
    rf.replaceWithText (report);

    {
        const juce::SpinLock::ScopedLockType sl (chainTextLock);
        chainText = newChain->plugins.empty() ? juce::String ("Nenhum dos seus plugins serviu.")
                                              : "Meus plugins: " + newChain->labels.joinIntoString (", ");
    }
    installChain (newChain->plugins.empty() ? nullptr : std::move (newChain));
   #else
    juce::ignoreUnused (needs, amt);
   #endif
}

Learned AutoMixProcessor::learnedCopy() const
{
    const juce::SpinLock::ScopedLockType sl (learnedLock);
    return learned;
}

void AutoMixProcessor::updateTrackProperties (const TrackProperties& p)
{
    {
        const juce::SpinLock::ScopedLockType sl (nameLock);
        trkName = p.name;
    }
    nameRole = (int) roleFromName (p.name.toStdString());
}

juce::String AutoMixProcessor::trackName() const
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    return trkName;
}

juce::String AutoMixProcessor::statusText() const
{
    const Learned L = learnedCopy();
    juce::String s;
    if (amLearning) return "Ouvindo... toque a musica (ou o trecho mais cheio) e aperte PARAR.";
    if (! L.valid) return "Ainda nao ouviu a musica. Aperte OUVIR, toque a musica e depois aperte PARAR.";

    if (isVoice())
    {
        const auto vs = voiceSettings();
        const int k = effectiveKey();
        s << "Voz: entrada " << juce::String (L.inputLufs, 1) << " LUFS, ganho " << juce::String (L.gainDb + L.calibTrimDb, 1) << " dB\n";
        s << "Tom: " << (k > 0 ? juce::String (keyNamesPt[k - 1]) : juce::String ("?")) << ((int) std::lround (pKey->load()) == 0 ? " (detectado)" : "") << "\n";
        s << "Afinacao " << juce::String ((int) (vs.tune * 100)) << "% | reverb " << juce::String ((int) (vs.reverb * 100)) << "% | eco " << juce::String ((int) (vs.delay * 100))
          << "% | dobra " << juce::String ((int) (vs.width * 100)) << "%\n";
        if (pitchActive())
        {
            s << "Pitch " << juce::String (pitchSt(), 1) << " st | formante " << juce::String (formantSt(), 1) << " st";
            if (tuneKey() != k && k > 0) s << " | Auto-Tune em " << keyNamesPt[tuneKey() - 1] << " (compensado)";
            s << "\n";
        }
        s << (L.calibDone ? "Calibrado." : "Calibrando volume... deixe tocar.");
    }
    else if (isMaster())
    {
        s << "Entrada medida: " << juce::String (L.inputLufs, 1) << " LUFS  |  ganho: " << juce::String (L.gainDb + L.calibTrimDb, 1) << " dB\n";
        s << "EQ de referencia: ";
        for (int b = 0; b < 9; ++b)
            if (std::abs (L.eqGain[b] * amount) >= 0.5f)
                s << (masterEqFreqs[b] >= 1000.0f ? juce::String (masterEqFreqs[b] / 1000.0f, 1) + "k" : juce::String ((int) masterEqFreqs[b]))
                  << (L.eqGain[b] > 0 ? " +" : " ") << juce::String (L.eqGain[b] * amount, 1) << "  ";
        s << "\nMultibanda: sub " << juce::String (mband.grDb[0], 1) << " | med " << juce::String (mband.grDb[1], 1) << " | agudo " << juce::String (mband.grDb[2], 1) << " dB\n";
        s << (L.calibDone ? "Calibrado." : "Calibrando volume final... deixe tocar.");
    }
    else
    {
        s << "Entrada medida: " << juce::String (L.inputLufs, 1) << " LUFS  |  ganho: " << juce::String (L.gainDb + L.calibTrimDb, 1) << " dB\n";
        if (L.numCuts == 0) s << "Sem ressonancias para cortar.\n";
        else
        {
            s << "Cortes: ";
            for (int i = 0; i < L.numCuts; ++i)
                s << juce::String ((int) L.cutFreq[i]) << " Hz " << juce::String (L.cutGain[i] * amount, 1) << " dB" << (i + 1 < L.numCuts ? ", " : "\n");
        }
        s << (L.calibDone ? "Calibrado." : "Calibrando volume final... deixe tocar.");
    }
    if (! isMaster() && pSmartEq->load() > 0.5f && tameDepth > 0.0f)
        s << "\nEQ inteligente: " << (internalTamerActive() ? juce::String ("interno, corte medio ") + juce::String (dispTame.load(), 1) + " dB"
                                                             : juce::String ("soothe2"));
    const auto ci = chainInfo();
    if (ci.isNotEmpty()) s << "\n" << ci;
    return s;
}

void AutoMixProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    const Learned L = learnedCopy();
    auto* e = xml->createNewChildElement ("Learned");
    e->setAttribute ("valid", L.valid ? 1 : 0);
    e->setAttribute ("inputLufs", L.inputLufs);
    e->setAttribute ("gainDb", L.gainDb);
    e->setAttribute ("numCuts", L.numCuts);
    for (int i = 0; i < 3; ++i)
    {
        e->setAttribute ("f" + juce::String (i), L.cutFreq[i]);
        e->setAttribute ("g" + juce::String (i), L.cutGain[i]);
        e->setAttribute ("q" + juce::String (i), L.cutQ[i]);
    }
    e->setAttribute ("tilt", L.tiltSlope);
    e->setAttribute ("detRole", L.detectedRole);
    e->setAttribute ("calibDone", L.calibDone ? 1 : 0);
    e->setAttribute ("calibIter", L.calibIter);
    e->setAttribute ("calibTrim", L.calibTrimDb);
    e->setAttribute ("crest", L.crest);
    e->setAttribute ("dynFrac", L.dynFrac);
    e->setAttribute ("highFrac", L.highFrac);
    e->setAttribute ("corr", L.corr);
    e->setAttribute ("noise", L.noiseFloorDb);
    e->setAttribute ("harm", L.harmRatioDb);
    for (int b = 0; b < 9; ++b) e->setAttribute ("eq" + juce::String (b), L.eqGain[b]);
    e->setAttribute ("key", L.detectedKey);
    {
        const auto v = voiceSettings();
        auto* ve = xml->createNewChildElement ("Voice");
        const float vals[] = { v.hpf, v.body, v.mud, v.presence, v.air, v.deess, v.comp, v.sat, v.width, v.delay, v.delayBeats, v.reverb, v.room, v.tune, v.tuneSpeed, v.telephone, v.lofi, v.levelDb };
        juce::StringArray a; for (float f : vals) a.add (juce::String (f, 4));
        ve->setAttribute ("v", a.joinIntoString (","));
        ve->setAttribute ("cmd", voiceCmd);
        ve->setAttribute ("reply", voiceReply());
    }
    copyXmlToBinary (*xml, destData);
}

void AutoMixProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr) return;
    Learned L;
    if (auto* e = xml->getChildByName ("Learned"))
    {
        L.valid = e->getIntAttribute ("valid") != 0;
        L.inputLufs = (float) e->getDoubleAttribute ("inputLufs", -150.0);
        L.gainDb = (float) e->getDoubleAttribute ("gainDb");
        L.numCuts = juce::jlimit (0, 3, e->getIntAttribute ("numCuts"));
        for (int i = 0; i < 3; ++i)
        {
            L.cutFreq[i] = (float) e->getDoubleAttribute ("f" + juce::String (i), 1000.0);
            L.cutGain[i] = (float) e->getDoubleAttribute ("g" + juce::String (i));
            L.cutQ[i]    = (float) e->getDoubleAttribute ("q" + juce::String (i), 4.0);
        }
        L.tiltSlope = (float) e->getDoubleAttribute ("tilt");
        L.detectedRole = juce::jlimit (0, (int) Role::Count - 1, e->getIntAttribute ("detRole"));
        L.calibDone = e->getIntAttribute ("calibDone") != 0;
        L.calibIter = e->getIntAttribute ("calibIter");
        L.calibTrimDb = (float) e->getDoubleAttribute ("calibTrim");
        L.crest = (float) e->getDoubleAttribute ("crest");
        L.dynFrac = (float) e->getDoubleAttribute ("dynFrac");
        L.highFrac = (float) e->getDoubleAttribute ("highFrac", 0.1);
        L.corr = (float) e->getDoubleAttribute ("corr", 1.0);
        L.noiseFloorDb = (float) e->getDoubleAttribute ("noise", -120.0);
        L.harmRatioDb = (float) e->getDoubleAttribute ("harm", -10.0);
        for (int b = 0; b < 9; ++b) L.eqGain[b] = (float) e->getDoubleAttribute ("eq" + juce::String (b));
        L.detectedKey = juce::jlimit (0, 24, e->getIntAttribute ("key"));
        xml->removeChildElement (e, true);
    }
    if (auto* ve = xml->getChildByName ("Voice"))
    {
        auto a = juce::StringArray::fromTokens (ve->getStringAttribute ("v"), ",", "");
        if (a.size() >= 18)
        {
            VoiceSettings v;
            float* f[] = { &v.hpf, &v.body, &v.mud, &v.presence, &v.air, &v.deess, &v.comp, &v.sat, &v.width, &v.delay, &v.delayBeats, &v.reverb, &v.room, &v.tune, &v.tuneSpeed, &v.telephone, &v.lofi, &v.levelDb };
            for (int i = 0; i < 18; ++i) *f[i] = a[i].getFloatValue();
            const juce::SpinLock::ScopedLockType sl (voiceLock);
            voiceSet = v;
            voiceCmd = ve->getStringAttribute ("cmd");
            voiceReplyText = ve->getStringAttribute ("reply");
        }
        xml->removeChildElement (ve, true);
        voiceVersion.fetch_add (1);
    }
    if (xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
    {
        const juce::SpinLock::ScopedLockType sl (learnedLock);
        learned = L;
    }
    learnedVersion.fetch_add (1);
    chainDirty = true;
}

juce::AudioProcessorEditor* AutoMixProcessor::createEditor() { return new AutoMixEditor (*this); }

} // namespace amu

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new amu::AutoMixProcessor(); }
