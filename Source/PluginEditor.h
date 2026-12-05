#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class AeroSphereAIMasterAudioProcessorEditor : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit AeroSphereAIMasterAudioProcessorEditor(AeroSphereAIMasterAudioProcessor&);
    ~AeroSphereAIMasterAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    AeroSphereAIMasterAudioProcessor& audioProcessor;

    juce::ComboBox aiModelBox;
    juce::ComboBox formatBox;
    juce::TextButton listenThenMasterButton { "1. AI LISTEN -> 2. MASTER" };

    juce::Label modelLabel;
    juce::Label formatLabel;
    juce::Label aiStatusLabel;

    juce::Slider upLiftSlider;
    juce::Slider spread16DSlider;
    juce::Slider leftThickSlider;
    juce::Slider volTrimSlider;

    juce::Label upLiftLabel;
    juce::Label spread16DLabel;
    juce::Label leftThickLabel;
    juce::Label volTrimLabel;

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    std::unique_ptr<ComboAttachment> aiModelAttach;
    std::unique_ptr<ComboAttachment> formatAttach;

    std::unique_ptr<SliderAttachment> upLiftAttach;
    std::unique_ptr<SliderAttachment> spread16DAttach;
    std::unique_ptr<SliderAttachment> leftThickAttach;
    std::unique_ptr<SliderAttachment> volTrimAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AeroSphereAIMasterAudioProcessorEditor)
};
