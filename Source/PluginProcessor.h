#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP.h"
#include "Profiles.h"
#include "SharedBus.h"
#include "PluginBrain.h"
#include "VoiceChain.h"
#include "PitchShifter.h"

namespace amu
{

// O que foi aprendido na analise (salvo junto com o projeto)
struct Learned
{
    bool  valid = false;
    float inputLufs = -150.0f;     // loudness ativa medida na entrada
    float gainDb = 0.0f;           // ganho automatico
    int   numCuts = 0;
    float cutFreq[3] {}, cutGain[3] {}, cutQ[3] {};
    float tiltSlope = 0.0f;        // dB/oitava medido
    int   detectedRole = 0;        // role sugerido pelo espectro (0 = nao detectado)
    // calibracao fina (segunda passada medindo a saida)
    bool  calibDone = false;
    int   calibIter = 0;
    float calibTrimDb = 0.0f;
    // medidas para o cerebro escolher plugins
    float crest = 0.0f, dynFrac = 0.0f, highFrac = 0.0f, corr = 1.0f, noiseFloorDb = -120.0f;
    float harmRatioDb = -10.0f;    // energia 150-1500 Hz vs abaixo de 100 Hz (808 puro = bem negativo)
    float eqGain[9] {};            // EQ de referencia do master (dB por banda)
    int   detectedKey = 0;         // 1..24 (tom detectado na analise), 0 = nao detectado
};

// plugins do usuario carregados dentro do AutoMix
struct HostedChain
{
    std::vector<std::unique_ptr<juce::AudioPluginInstance>> plugins;
    juce::StringArray labels;
    int latency = 0;
};

class AutoMixProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    AutoMixProcessor();
    ~AutoMixProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "AutoMix Underground"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override;

    // ---- usado pela interface e pelos testes
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void toggleGlobalLearn();
    bool isLearning() const { return amLearning.load(); }
    int  instanceCount() const { return SharedBus::get().countInstances(); }

    bool  isMaster() const;
    bool  isVoice() const;
    // modo VOZ
    juce::String applyVoiceText (const juce::String& text);   // message thread
    juce::String voiceReply() const;
    VoiceSettings voiceSettings() const;
    int effectiveKey() const;      // 1..24 ou 0
    int tuneKey() const;           // tom passado ao Auto-Tune (compensa o pitch shift)
    float pitchSt() const;
    float formantSt() const;
    bool pitchActive() const;
    float deessDb() const { return voice.deessDb; }
    Role  effectiveRole() const { return (Role) effRole.load(); }
    Genre effectiveGenre() const { return (Genre) effGenre.load(); }
    float targetLufs() const { return curTarget.load(); }
    float outShortLufs() const { return dispShort.load(); }
    float outIntegratedLufs() const { return dispIntegrated.load(); }
    float gainReductionDb() const { return dispGr.load(); }
    float duckDb() const { return dispDuck.load(); }
    float outPeak() const { return dispPeak.load(); }
    float tameDb() const { return dispTame.load(); }
    bool internalTamerActive() const;
    juce::String trackName() const;
    Learned learnedCopy() const;
    juce::String statusText() const;

    // cadeia de plugins externos
    void rebuildChainNow();                                    // message thread
    void setChainForTest (std::unique_ptr<HostedChain> c);    // testes
    juce::String chainInfo() const;
    bool chainHasFailed() const { return chainFailed.load(); }
    static Analysis analysisFrom (const Learned& L);

    // forca o nome da faixa (testes / hosts sem suporte)
    void setTrackNameForTest (const juce::String& n) { TrackProperties p; p.name = n; updateTrackProperties (p); }

private:
    void timerCallback() override;
    void runChain (juce::AudioBuffer<float>&);
    void installChain (std::unique_ptr<HostedChain>);
    void startLearn();
    void finishLearn();
    void updateConfig (int numCh);
    void processTrack (juce::AudioBuffer<float>&);
    void processMaster (juce::AudioBuffer<float>&);
    void processVoice (juce::AudioBuffer<float>&);
    float trackTargetLufs (Role r, Genre g) const;
    Role  roleFromSpectrum (const std::array<float, SpectrumLearner::numBands>& db, float crest, float dynFrac) const;

    double sr = 48000.0;
    int maxBlock = 512;
    int slotIndex = -1;

    // aprendizado
    std::atomic<bool> amLearning { false };
    int lastGeneration = -1;
    LoudnessMeter meterIn, meterOut;
    SpectrumLearner spectrum;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> fftBuf;
    float learnPeak = 0.0f;
    std::vector<float> chunkDb;
    float chunkAcc = 0.0f;
    int chunkCount = 0, chunkLen = 240;
    float prevCalibTrim = 0.0f, prevCalibOut = 0.0f;
    Learned learned;
    mutable juce::SpinLock learnedLock;
    std::atomic<int> learnedVersion { 0 };

    // cadeia de faixa
    Biquad hpf1, hpf2, cuts[3], shelf, vocalDip, lofiLp;
    LR4 monoSplit, duckSplit, kickDetSplit;
    Biquad vocalDetHp, vocalDetLp;
    Compressor comp;
    Envelope kickEnv, vocalEnv, duckSmooth;
    float kickPeak = 0.0f, vocalPeakDb = -100.0f;
    float smoothGain = 1.0f, smoothPost = 1.0f;
    float curDipDb = 0.0f;
    int dipCounter = 0;

    // rap/trap: harmonicos do 808, presenca e "cola" do vocal
    Biquad harmHp1, harmHp2, presence, slapHp, slapLp;
    float harmAmt = 0.0f, harmDrive = 4.0f, vocSatMix = 0.0f, slapMix = 0.0f, harmEnv = 0.0f, harmRel = 0.9999f;
    std::vector<float> dly[2];
    int dlyPos = 0, slapSamples = 0, slapOffsetR = 0;
    double hostBpm = 0.0;

    // cadeia do master
    Biquad mLow, mHigh, mLp, mEq[9], mSideHi, mHarmHp1, mHarmHp2;
    LR4 mSubSplit;
    MultibandAuto mband;
    SpectralTamer mTamer;
    float mHarmAmt = 0.0f, mHarmEnv = 0.0f, mTameDepth = 0.0f;
    bool masterTamerActive() const;
    LR4 mMono;
    Compressor glue;
    Envelope glueRms;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    LookaheadLimiter limiter, tpLimiter;
    SpectralTamer tamer;
    float tameDepth = 0.0f;
    std::atomic<bool> chainHasTamer { false };
    std::atomic<float> dispTame { 0.0f };
    std::unique_ptr<juce::dsp::Oversampling<float>> tpOs;
    juce::AudioBuffer<float> tpBuf;
    float mClipT = 1.0f, mCeil = 0.89f;
    int masterLatency = 0;

    // configuracao atual
    juce::int64 cfgKey = -1;
    RoleProfile rp {};
    GenreProfile gp {};
    float amount = 1.0f;
    bool hasLofiLp = false;

    std::atomic<int> effRole { 0 }, effGenre { 1 }, nameRole { 0 };
    std::atomic<float> curTarget { -18.0f }, dispShort { -150.0f }, dispIntegrated { -150.0f }, dispGr { 0.0f }, dispDuck { 0.0f }, dispPeak { 0.0f };
    int dispCounter = 0;
    juce::String trkName;
    mutable juce::SpinLock nameLock;

    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pRole = nullptr;
    std::atomic<float>* pGenre = nullptr;
    std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pTrim = nullptr;
    std::atomic<float>* pActive = nullptr;
    std::atomic<float>* pExternal = nullptr;
    std::atomic<float>* pSmartEq = nullptr;
    std::atomic<float>* pKey = nullptr;
    std::atomic<float>* pPitch = nullptr;
    std::atomic<float>* pFormant = nullptr;
    PitchShifter shifter;
    bool shifterWasActive = false;
    std::atomic<int> stableShift { 0 };   // semitons inteiros (mod 12) ja estaveis por ~1 s
    int shiftCandidate = 0, shiftTicks = 0;

    VoiceChain voice;
    VoiceSettings voiceSet;
    juce::String voiceCmd, voiceReplyText;
    mutable juce::SpinLock voiceLock;
    std::atomic<int> voiceVersion { 0 };

    std::unique_ptr<HostedChain> chain;
    juce::SpinLock chainLock;
    std::atomic<bool> chainDirty { false }, chainFailed { false }, wantMeterReset { false };
    std::atomic<int> chainLatency { 0 };
    juce::int64 chainKey = -1;
    juce::String chainText;
    mutable juce::SpinLock chainTextLock;
    juce::AudioBuffer<float> scratch;
    juce::MidiBuffer emptyMidi;
    double sLL = 0, sRR = 0, sLR = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMixProcessor)
};

} // namespace amu
