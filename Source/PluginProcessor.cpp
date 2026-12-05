#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray& AeroSphereAIMasterAudioProcessor::getOutputFormatList()
{
    static const juce::StringArray formats {
        "16D Buds / 16CH Sphere",
        "7.1 SDDS (8CH)",
        "7.1 Surround (8CH)",
        "7.1.4 Atmos / Height (12CH)",
        "9.1.6 Immersive (16CH)",
        "5.1 Film (6CH)",
        "5.1 ITU (6CH)",
        "5.1.4 Height (10CH)",
        "7.0.2 (9CH)",
        "7.0.4 (11CH)",
        "7.1.2 (10CH)",
        "9.0.4 (13CH)",
        "9.0.6 (15CH)",
        "9.1.2 (12CH)",
        "9.1.4 (14CH)",
        "Quad (4CH)",
        "LRCS (4CH)",
        "SOA ambiX (9CH)",
        "TOA ambiX (16CH)",
        "2.0 True Stereo (2CH)"
    };
    return formats;
}

int AeroSphereAIMasterAudioProcessor::getFormatChannelCount(int formatIndex)
{
    switch (formatIndex)
    {
        case 0:  return 16;
        case 1:  return 8;
        case 2:  return 8;
        case 3:  return 12;
        case 4:  return 16;
        case 5:  return 6;
        case 6:  return 6;
        case 7:  return 10;
        case 8:  return 9;
        case 9:  return 11;
        case 10: return 10;
        case 11: return 13;
        case 12: return 15;
        case 13: return 12;
        case 14: return 14;
        case 15: return 4;
        case 16: return 4;
        case 17: return 9;
        case 18: return 16;
        case 19: return 2;
        default: return 16;
    }
}

const juce::StringArray& AeroSphereAIMasterAudioProcessor::getAiMasterModelNames()
{
    static const juce::StringArray models {
        "AI Auto-Pick: Smart Song Master",
        "AI Master 1: 16D Overhead Lift + Phone Full",
        "AI Master 2: 7.1 SDDS Warm Low-Vol Lift",
        "AI Master 3: Left Vocal Body + Sky Lift",
        "AI Master 4: Pure Rotation Keep (Zero Jump)",
        "AI Master 5: 9.1.6 / 16D Lush Sphere"
    };
    return models;
}

static juce::AudioChannelSet makeBusSetWithChannels(int numCh)
{
    if (numCh <= 1) return juce::AudioChannelSet::mono();
    if (numCh == 2) return juce::AudioChannelSet::stereo();
    return juce::AudioChannelSet::discreteChannels(numCh);
}

AeroSphereAIMasterAudioProcessor::AeroSphereAIMasterAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("16D Input", makeBusSetWithChannels(maxBusChannels), true)
                     .withOutput("16D Output", makeBusSetWithChannels(maxBusChannels), true)),
      apvts(*this, nullptr, "AI_MASTER_16D_STATE", createParameterLayout())
{
    aiModelParam = apvts.getRawParameterValue("ai_model");
    formatParam = apvts.getRawParameterValue("out_format");
    elevationParam = apvts.getRawParameterValue("up_lift");
    ch16SpreadParam = apvts.getRawParameterValue("ch16_spread");
    leftThickParam = apvts.getRawParameterValue("left_vocal_thick");
    masterVolGuardParam = apvts.getRawParameterValue("vol_trim_db");
}

juce::AudioProcessorValueTreeState::ParameterLayout AeroSphereAIMasterAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "ai_model", 1 }, "AI Master Model", getAiMasterModelNames(), 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "out_format", 1 }, "Output Format", getOutputFormatList(), 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "up_lift", 1 }, "Audio Up Lift",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 85.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "ch16_spread", 1 }, "16D Channels Fill",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 94.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "left_vocal_thick", 1 }, "Left Vocal Body",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 60.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "vol_trim_db", 1 }, "Safe Level Trim",
        juce::NormalisableRange<float>(-12.0f, 2.0f, 0.05f), 0.5f));

    return { params.begin(), params.end() };
}

void AeroSphereAIMasterAudioProcessor::prepareToPlay(double sampleRate, int)
{
    fs = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    listenDurationSamples = static_cast<uint64_t>(fs * 3.0);

    sumSqL = sumSqR = sumDiffSqL = sumDiffSqR = 0.0;
    peakAbs = 1e-6;
    sampleCounter = 0;

    subStateL = subStateR = lowMidStateL = lowMidStateR = presenceStateL = presenceStateR = leftBodyState = 0.0;
    wetFbL = wetFbR = 0.0;
    upPosL = upPosR = wetPosL = wetPosR = 0;

    std::fill(upBufL.begin(), upBufL.end(), 0.0f);
    std::fill(upBufR.begin(), upBufR.end(), 0.0f);
    std::fill(wetBufL.begin(), wetBufL.end(), 0.0f);
    std::fill(wetBufR.begin(), wetBufR.end(), 0.0f);

    curElevation = (elevationParam != nullptr) ? elevationParam->load() : 85.0f;
    cur16DSpread = ((ch16SpreadParam != nullptr) ? ch16SpreadParam->load() : 94.0f) * 0.01f;
    curLeftThick = 1.0f + ((leftThickParam != nullptr) ? leftThickParam->load() : 60.0f) * 0.01f;
    curGainScale = 1.0f;
    envFollower = 0.0f;
}

bool AeroSphereAIMasterAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn.isDisabled() || mainOut.isDisabled())
        return false;

    const int inCh = mainIn.size();
    const int outCh = mainOut.size();

    if (inCh < 1 || inCh > maxBusChannels)
        return false;

    if (outCh < 2 || outCh > maxBusChannels)
        return false;

    return true;
}

void AeroSphereAIMasterAudioProcessor::startAiListenCycle()
{
    listenStartSample = sampleCounter;
    sumSqL = sumSqR = sumDiffSqL = sumDiffSqR = 0.0;
    peakAbs = 1e-6;
    listenProgressPct.store(0.0f);
    masteringActive.store(false);
    aiPhase.store(static_cast<int>(AiListenPhase::Listening));
    listenRequested.store(true);
}

int AeroSphereAIMasterAudioProcessor::pickBestAiModelForSong() const
{
    const float rmsDb = detectedRmsDb.load();
    const float bright = detectedBrightness.load();
    const float leftBias = detectedLeftBiasDb.load();

    if (std::abs(leftBias) > 1.2f)
        return 3;
    if (bright > 0.28f)
        return 5;
    if (rmsDb < -17.0f)
        return 1;
    if (rmsDb > -12.0f)
        return 2;
    return 1;
}

void AeroSphereAIMasterAudioProcessor::applyAiMasteringNow()
{
    if (sampleCounter > 0)
    {
        const double invN = 1.0 / static_cast<double>(sampleCounter);
        const double rms = std::sqrt(0.5 * (sumSqL + sumSqR) * invN + 1e-12);
        const double rmsDb = 20.0 * std::log10(rms);
        const double crestDb = 20.0 * std::log10(std::max(peakAbs, 1e-12) / rms);
        const double lrBiasDb = 10.0 * std::log10((sumSqL * invN + 1e-12) / (sumSqR * invN + 1e-12));
        const double hfRatio = (sumDiffSqL + sumDiffSqR) / (sumSqL + sumSqR + 1e-12);

        detectedRmsDb.store(static_cast<float>(rmsDb));
        detectedCrestDb.store(static_cast<float>(crestDb));
        detectedLeftBiasDb.store(static_cast<float>(lrBiasDb));
        detectedBrightness.store(static_cast<float>(hfRatio));
    }

    const int selected = (aiModelParam != nullptr) ? static_cast<int>(aiModelParam->load()) : 0;
    const int resolvedModel = (selected == 0) ? pickBestAiModelForSong() : selected;
    activeAiModelIndex.store(resolvedModel);

    listenRequested.store(false);
    listenProgressPct.store(100.0f);
    masteringActive.store(true);
    aiPhase.store(static_cast<int>(AiListenPhase::MasteringReady));
}

AeroSphereAIMasterAudioProcessor::MasterProfileConfig AeroSphereAIMasterAudioProcessor::getAdaptedMasterProfile(int modelIndex) const
{
    const float rmsDb = detectedRmsDb.load();
    const float bright = detectedBrightness.load();
    const float leftBias = detectedLeftBiasDb.load();

    // Low-volume clarity & phone speaker fullness boost when RMS is moderate/low
    float trimBoost = 0.4f;
    if (rmsDb > -11.0f)
        trimBoost = -1.2f;
    else if (rmsDb > -14.0f)
        trimBoost = -0.3f;
    else if (rmsDb < -18.0f)
        trimBoost = 1.2f;

    float airTrim = (bright > 0.25f) ? -0.25f : 0.55f;
    float leftBodyTrim = (leftBias > 1.0f) ? -0.20f : 0.35f;

    switch (modelIndex)
    {
        case 1:
            return { trimBoost, 0.75f, 1.35f, 2.15f + airTrim, 84.0f, 95.0f, 1.45f + leftBodyTrim, 0.20f };
        case 2:
            return { trimBoost, 1.05f, 1.50f, 1.80f + airTrim, 80.0f, 98.0f, 1.75f + leftBodyTrim, 0.18f };
        case 3:
            return { trimBoost, 0.65f, 1.45f, 1.95f + airTrim, 86.0f, 94.0f, 2.35f + leftBodyTrim, 0.19f };
        case 4:
            return { trimBoost, 0.60f, 1.15f, 1.50f + airTrim, 74.0f, 90.0f, 1.25f + leftBodyTrim, 0.16f };
        case 5:
        default:
            return { trimBoost, 0.85f, 1.40f, 2.05f + airTrim, 88.0f, 99.0f, 1.65f + leftBodyTrim, 0.22f };
    }
}

float AeroSphereAIMasterAudioProcessor::readDelay(std::array<float, maxDelaySamples>& buf, int& pos, float inSample, int delaySamples)
{
    const int d = juce::jlimit(1, maxDelaySamples - 2, delaySamples);
    buf[pos] = inSample;
    int readIdx = pos - d;
    if (readIdx < 0)
        readIdx += maxDelaySamples;
    const float out = buf[readIdx];
    pos = (pos + 1) % maxDelaySamples;
    return out;
}

float AeroSphereAIMasterAudioProcessor::softNoClip(float x, float ceiling)
{
    const float knee = ceiling * 0.90f;
    if (std::abs(x) <= knee)
        return x;
    return ceiling * std::tanh(x / ceiling);
}

void AeroSphereAIMasterAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalIn = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    if (numSamples == 0 || totalOut == 0)
        return;

    const int fmtIdx = (formatParam != nullptr) ? static_cast<int>(formatParam->load()) : 0;
    const int desiredCh = juce::jlimit(2, totalOut, getFormatChannelCount(fmtIdx));
    activeOutputChannels.store(desiredCh);

    const float* srcL = buffer.getReadPointer(0);
    const float* srcR = (totalIn > 1) ? buffer.getReadPointer(1) : srcL;

    std::vector<float> dryL(static_cast<size_t>(numSamples), 0.0f);
    std::vector<float> dryR(static_cast<size_t>(numSamples), 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        const double sL = static_cast<double>(srcL[i]);
        const double sR = static_cast<double>(srcR[i]);
        dryL[static_cast<size_t>(i)] = static_cast<float>(sL);
        dryR[static_cast<size_t>(i)] = static_cast<float>(sR);

        sumSqL += sL * sL;
        sumSqR += sR * sR;
        peakAbs = std::max(peakAbs, std::max(std::abs(sL), std::abs(sR)));

        if (i > 0)
        {
            const double dL = sL - static_cast<double>(srcL[i - 1]);
            const double dR = sR - static_cast<double>(srcR[i - 1]);
            sumDiffSqL += dL * dL;
            sumDiffSqR += dR * dR;
        }
        ++sampleCounter;
    }

    if (listenRequested.load())
    {
        const uint64_t elapsed = (sampleCounter >= listenStartSample) ? (sampleCounter - listenStartSample) : 0;
        const float pct = juce::jlimit(0.0f, 100.0f,
            (listenDurationSamples > 0) ? (100.0f * static_cast<float>(elapsed) / static_cast<float>(listenDurationSamples)) : 100.0f);
        listenProgressPct.store(pct);

        if (elapsed >= listenDurationSamples)
        {
            applyAiMasteringNow();
        }
    }

    if ((sampleCounter % static_cast<uint64_t>(fs * 0.5)) < static_cast<uint64_t>(numSamples))
    {
        const double invN = 1.0 / static_cast<double>(std::max<uint64_t>(1, sampleCounter));
        const double rms = std::sqrt(0.5 * (sumSqL + sumSqR) * invN + 1e-12);
        const double rmsDb = 20.0 * std::log10(rms);
        const double crestDb = 20.0 * std::log10(std::max(peakAbs, 1e-12) / rms);
        const double lrBiasDb = 10.0 * std::log10((sumSqL * invN + 1e-12) / (sumSqR * invN + 1e-12));
        const double hfRatio = (sumDiffSqL + sumDiffSqR) / (sumSqL + sumSqR + 1e-12);

        detectedRmsDb.store(static_cast<float>(rmsDb));
        detectedCrestDb.store(static_cast<float>(crestDb));
        detectedLeftBiasDb.store(static_cast<float>(lrBiasDb));
        detectedBrightness.store(static_cast<float>(hfRatio));
    }

    const bool isMasteringNow = masteringActive.load();
    const int selectedBox = (aiModelParam != nullptr) ? static_cast<int>(aiModelParam->load()) : 0;
    const int modelIdx = isMasteringNow
        ? ((selectedBox == 0) ? activeAiModelIndex.load() : selectedBox)
        : 1;

    const MasterProfileConfig aiCfg = getAdaptedMasterProfile(modelIdx);

    const float userUp = (elevationParam != nullptr) ? elevationParam->load() : 85.0f;
    const float userSpread = ((ch16SpreadParam != nullptr) ? ch16SpreadParam->load() : 94.0f) * 0.01f;
    const float userLeftThick = ((leftThickParam != nullptr) ? leftThickParam->load() : 60.0f) * 0.01f;
    const float userTrimDb = (masterVolGuardParam != nullptr) ? masterVolGuardParam->load() : 0.5f;

    const float targetElevNorm = isMasteringNow
        ? juce::jlimit(0.0f, 1.0f, (0.4f * aiCfg.elevationDeg + 0.6f * userUp) / 100.0f)
        : 0.0f;

    const float targetSpread = isMasteringNow
        ? juce::jlimit(0.0f, 1.0f, 0.5f * (aiCfg.channel16DBalance * 0.01f) + 0.5f * userSpread)
        : 0.0f;

    const float targetLeftThickGain = isMasteringNow
        ? juce::Decibels::decibelsToGain(juce::jlimit(0.0f, 2.8f, aiCfg.leftVocalThickDb * (0.45f + 0.75f * userLeftThick)))
        : 1.0f;

    const float combinedDb = isMasteringNow
        ? juce::jlimit(-18.0f, 2.5f, aiCfg.trimOffsetDb + userTrimDb)
        : juce::jlimit(-12.0f, 2.0f, userTrimDb);
    const float targetMasterGain = juce::Decibels::decibelsToGain(combinedDb);

    // Band splits for audible upward lift & rich phone speaker presence:
    // - Sub/Low (< 160Hz): warm weight without mud
    // - Low-Mid (160Hz - 850Hz): fills phone speakers so sound doesn't feel thin/dry
    // - Upper Presence / Air (> 2.6kHz): lifts audio upward & opens headroom at low volume
    const float subCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 160.0 / fs));
    const float lowMidCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 850.0 / fs));
    const float presCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 2600.0 / fs));
    const float bodyCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 340.0 / fs));
    const float dampCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 4200.0 / fs));

    const float lowGain = isMasteringNow
        ? juce::Decibels::decibelsToGain(aiCfg.lowBodyDb)
        : 1.0f;
    const float presGain = isMasteringNow
        ? juce::Decibels::decibelsToGain(aiCfg.phonePresenceDb + 1.2f * targetElevNorm)
        : 1.0f;
    const float airGain = isMasteringNow
        ? juce::Decibels::decibelsToGain(aiCfg.airLiftDb + 1.8f * targetElevNorm)
        : 1.0f;
    const float wetMix = isMasteringNow
        ? juce::jlimit(0.0f, 0.34f, aiCfg.wetAmbienceMix * (0.70f + 0.40f * targetElevNorm))
        : 0.0f;

    const int upDelaySamples = juce::jlimit(12, maxDelaySamples - 8, static_cast<int>(0.0022 * fs));
    const int wetDelayL = juce::jlimit(96, maxDelaySamples - 16, static_cast<int>(0.029 * fs));
    const int wetDelayR = juce::jlimit(96, maxDelaySamples - 16, static_cast<int>(0.037 * fs));

    std::vector<float> procL(static_cast<size_t>(numSamples), 0.0f);
    std::vector<float> procR(static_cast<size_t>(numSamples), 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        curElevation += 0.03f * (targetElevNorm - curElevation);
        cur16DSpread += 0.03f * (targetSpread - cur16DSpread);
        curLeftThick += 0.03f * (targetLeftThickGain - curLeftThick);
        curGainScale += 0.03f * (targetMasterGain - curGainScale);

        const float xL = dryL[static_cast<size_t>(i)];
        const float xR = dryR[static_cast<size_t>(i)];

        leftBodyState += bodyCoeff * (static_cast<double>(xL) - leftBodyState);
        const float inL = xL + static_cast<float>(leftBodyState) * (curLeftThick - 1.0f) * 0.45f;
        const float inR = xR;

        subStateL += subCoeff * (static_cast<double>(inL) - subStateL);
        subStateR += subCoeff * (static_cast<double>(inR) - subStateR);

        lowMidStateL += lowMidCoeff * (static_cast<double>(inL) - lowMidStateL);
        lowMidStateR += lowMidCoeff * (static_cast<double>(inR) - lowMidStateR);

        presenceStateL += presCoeff * (static_cast<double>(inL) - presenceStateL);
        presenceStateR += presCoeff * (static_cast<double>(inR) - presenceStateR);

        const float subL = static_cast<float>(subStateL);
        const float subR = static_cast<float>(subStateR);
        const float bodyBandL = static_cast<float>(lowMidStateL - subStateL);
        const float bodyBandR = static_cast<float>(lowMidStateR - subStateR);
        const float presBandL = static_cast<float>(presenceStateL - lowMidStateL);
        const float presBandR = static_cast<float>(presenceStateR - lowMidStateR);
        const float airBandL = inL - static_cast<float>(presenceStateL);
        const float airBandR = inR - static_cast<float>(presenceStateR);

        // Full phone & low-volume body + upward lift
        const float shapedL = subL * lowGain + bodyBandL * (1.0f + 0.25f * curElevation)
                            + presBandL * presGain + airBandL * airGain;
        const float shapedR = subR * lowGain + bodyBandR * (1.0f + 0.25f * curElevation)
                            + presBandR * presGain + airBandR * airGain;

        // Clear upward lift on upper band so audio visibly rises above head level even at low volume
        const float upperL = presBandL * presGain + airBandL * airGain;
        const float upperR = presBandR * presGain + airBandR * airGain;
        const float upL = readDelay(upBufL, upPosL, upperL, upDelaySamples);
        const float upR = readDelay(upBufR, upPosR, upperR, upDelaySamples + 9);

        const float liftAmt = 0.55f * curElevation;
        const float liftedL = shapedL + upL * liftAmt;
        const float liftedR = shapedR + upR * liftAmt;

        // Non-dry lush stereo ambience tail
        const float tapL = readDelay(wetBufL, wetPosL, liftedL + static_cast<float>(wetFbL) * 0.30f, wetDelayL);
        const float tapR = readDelay(wetBufR, wetPosR, liftedR + static_cast<float>(wetFbR) * 0.30f, wetDelayR);
        wetFbL += dampCoeff * (static_cast<double>(tapR) - wetFbL);
        wetFbR += dampCoeff * (static_cast<double>(tapL) - wetFbR);

        const float finalL = (liftedL * (1.0f - 0.45f * wetMix) + static_cast<float>(wetFbL) * wetMix) * curGainScale;
        const float finalR = (liftedR * (1.0f - 0.45f * wetMix) + static_cast<float>(wetFbR) * wetMix) * curGainScale;

        // Fast gentle low-vol makeup & smooth peak safety so low volume stays lifted and full
        const float peakSample = std::max(std::abs(finalL), std::abs(finalR));
        const float coeff = (peakSample > envFollower) ? 0.05f : 0.002f;
        envFollower += coeff * (peakSample - envFollower);

        float guard = 1.0f;
        if (envFollower > 0.90f)
            guard = 0.90f / envFollower;

        procL[static_cast<size_t>(i)] = softNoClip(finalL * guard, 0.97f);
        procR[static_cast<size_t>(i)] = softNoClip(finalR * guard, 0.97f);
    }

    // Real channel distribution (up to 16 channels) preserving original stereo/rotation movement
    for (int ch = 0; ch < totalOut; ++ch)
    {
        float* chOut = buffer.getWritePointer(ch);
        if (ch >= desiredCh)
        {
            std::fill_n(chOut, numSamples, 0.0f);
            continue;
        }

        const float frac = (desiredCh > 1)
            ? static_cast<float>(ch) / static_cast<float>(desiredCh - 1)
            : 0.0f;

        const float panPos = 0.5f + (frac - 0.5f) * (0.45f + 0.55f * cur16DSpread);
        const float lWeight = std::cos(panPos * 0.5f * static_cast<float>(M_PI));
        const float rWeight = std::sin(panPos * 0.5f * static_cast<float>(M_PI));
        const float gainNorm = 1.0f / std::sqrt(std::max(0.25f, lWeight * lWeight + rWeight * rWeight));

        for (int i = 0; i < numSamples; ++i)
        {
            const float sL = procL[static_cast<size_t>(i)];
            const float sR = procR[static_cast<size_t>(i)];
            const float outSample = (sL * lWeight + sR * rWeight) * gainNorm * 0.88f;
            chOut[i] = softNoClip(outSample, 0.97f);
        }
    }
}

juce::AudioProcessorEditor* AeroSphereAIMasterAudioProcessor::createEditor()
{
    return new AeroSphereAIMasterAudioProcessorEditor(*this);
}

void AeroSphereAIMasterAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void AeroSphereAIMasterAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AeroSphereAIMasterAudioProcessor();
}
