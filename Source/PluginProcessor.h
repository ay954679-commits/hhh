#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include <cmath>
#include <atomic>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class AeroSphereAIMasterAudioProcessor : public juce::AudioProcessor
{
public:
    enum class AiListenPhase : int
    {
        Idle = 0,
        Listening = 1,
        MasteringReady = 2
    };

    AeroSphereAIMasterAudioProcessor();
    ~AeroSphereAIMasterAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
   #endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void startAiListenCycle();
    void applyAiMasteringNow();

    static const juce::StringArray& getOutputFormatList();
    static const juce::StringArray& getAiMasterModelNames();
    static int getFormatChannelCount(int formatIndex);

    float getDetectedRmsDb() const noexcept { return detectedRmsDb.load(); }
    float getDetectedCrestDb() const noexcept { return detectedCrestDb.load(); }
    float getDetectedLeftBiasDb() const noexcept { return detectedLeftBiasDb.load(); }
    float getListenProgressPct() const noexcept { return listenProgressPct.load(); }
    int getAiListenPhaseInt() const noexcept { return aiPhase.load(); }
    int getActiveOutputChannelsCount() const noexcept { return activeOutputChannels.load(); }
    int getActiveAiModelIndex() const noexcept { return activeAiModelIndex.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static constexpr int maxBusChannels = 16;
    static constexpr int maxDelaySamples = 4096;

    struct MasterProfileConfig
    {
        float trimOffsetDb;
        float lowBodyDb;
        float phonePresenceDb;
        float airLiftDb;
        float elevationDeg;
        float channel16DBalance;
        float leftVocalThickDb;
        float wetAmbienceMix;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    int pickBestAiModelForSong() const;
    MasterProfileConfig getAdaptedMasterProfile(int modelIndex) const;
    float readDelay(std::array<float, maxDelaySamples>& buf, int& pos, float inSample, int delaySamples);
    static float softNoClip(float x, float ceiling);

    std::atomic<float>* aiModelParam = nullptr;
    std::atomic<float>* formatParam = nullptr;
    std::atomic<float>* elevationParam = nullptr;
    std::atomic<float>* ch16SpreadParam = nullptr;
    std::atomic<float>* leftThickParam = nullptr;
    std::atomic<float>* masterVolGuardParam = nullptr;

    std::atomic<int> aiPhase { static_cast<int>(AiListenPhase::Idle) };
    std::atomic<float> listenProgressPct { 0.0f };
    std::atomic<float> detectedRmsDb { -18.0f };
    std::atomic<float> detectedCrestDb { 10.0f };
    std::atomic<float> detectedLeftBiasDb { 0.0f };
    std::atomic<float> detectedBrightness { 0.2f };
    std::atomic<int> activeOutputChannels { 16 };
    std::atomic<int> activeAiModelIndex { 0 };

    std::atomic<bool> listenRequested { false };
    std::atomic<bool> masteringActive { false };

    uint64_t listenStartSample = 0;
    uint64_t listenDurationSamples = 0;

    double sumSqL = 0.0;
    double sumSqR = 0.0;
    double sumDiffSqL = 0.0;
    double sumDiffSqR = 0.0;
    double peakAbs = 1e-6;
    uint64_t sampleCounter = 0;

    double fs = 48000.0;

    float curElevation = 82.0f;
    float cur16DSpread = 0.94f;
    float curLeftThick = 1.20f;
    float curGainScale = 1.0f;
    float envFollower = 0.0f;

    // Multi-band state for true upward lift & phone speaker fullness
    double subStateL = 0.0, subStateR = 0.0;
    double lowMidStateL = 0.0, lowMidStateR = 0.0;
    double presenceStateL = 0.0, presenceStateR = 0.0;
    double leftBodyState = 0.0;

    std::array<float, maxDelaySamples> upBufL{};
    std::array<float, maxDelaySamples> upBufR{};
    std::array<float, maxDelaySamples> wetBufL{};
    std::array<float, maxDelaySamples> wetBufR{};
    double wetFbL = 0.0, wetFbR = 0.0;
    int upPosL = 0, upPosR = 0, wetPosL = 0, wetPosR = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AeroSphereAIMasterAudioProcessor)
};
