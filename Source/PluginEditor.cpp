#include "PluginEditor.h"

AeroSphereAIMasterAudioProcessorEditor::AeroSphereAIMasterAudioProcessorEditor(AeroSphereAIMasterAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    modelLabel.setText("AI MASTER MODELS (AUTO-PICK + 5 PROFILES)", juce::dontSendNotification);
    modelLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(modelLabel);

    aiModelBox.addItemList(AeroSphereAIMasterAudioProcessor::getAiMasterModelNames(), 1);
    addAndMakeVisible(aiModelBox);

    formatLabel.setText("REAL OUTPUT FORMAT (16D / 7.1 SDDS / CH)", juce::dontSendNotification);
    formatLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(formatLabel);

    formatBox.addItemList(AeroSphereAIMasterAudioProcessor::getOutputFormatList(), 1);
    addAndMakeVisible(formatBox);

    listenThenMasterButton.onClick = [this]() { audioProcessor.startAiListenCycle(); };
    addAndMakeVisible(listenThenMasterButton);

    aiStatusLabel.setText("Step 1: Click AI LISTEN to hear song, then Step 2 AI Masters", juce::dontSendNotification);
    aiStatusLabel.setColour(juce::Label::textColourId, juce::Colour(0xff7ee8fa));
    addAndMakeVisible(aiStatusLabel);

    auto makeKnob = [this](juce::Slider& s, juce::Label& l, const juce::String& title, const juce::String& suffix)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 20);
        s.setTextValueSuffix(suffix);
        addAndMakeVisible(s);

        l.setText(title, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setColour(juce::Label::textColourId, juce::Colours::white);
        addAndMakeVisible(l);
    };

    makeKnob(upLiftSlider, upLiftLabel, "UP LIFT", "%");
    makeKnob(spread16DSlider, spread16DLabel, "16D CH FILL", "%");
    makeKnob(leftThickSlider, leftThickLabel, "L-VOCAL BODY", "%");
    makeKnob(volTrimSlider, volTrimLabel, "SAFE TRIM", " dB");

    aiModelAttach = std::make_unique<ComboAttachment>(audioProcessor.apvts, "ai_model", aiModelBox);
    formatAttach = std::make_unique<ComboAttachment>(audioProcessor.apvts, "out_format", formatBox);

    upLiftAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "up_lift", upLiftSlider);
    spread16DAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "ch16_spread", spread16DSlider);
    leftThickAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "left_vocal_thick", leftThickSlider);
    volTrimAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "vol_trim_db", volTrimSlider);

    setSize(640, 330);
    startTimerHz(10);
}

void AeroSphereAIMasterAudioProcessorEditor::timerCallback()
{
    const int phase = audioProcessor.getAiListenPhaseInt();
    const float pct = audioProcessor.getListenProgressPct();
    const float rms = audioProcessor.getDetectedRmsDb();
    const int activeCh = audioProcessor.getActiveOutputChannelsCount();
    const int pickedModel = audioProcessor.getActiveAiModelIndex();

    juce::String phaseStr = "IDLE";
    if (phase == 1)
        phaseStr = "1. AI LISTENING (" + juce::String(pct, 0) + "%)";
    else if (phase == 2)
        phaseStr = "2. MASTERED [M" + juce::String(pickedModel) + "]";

    aiStatusLabel.setText(
        phaseStr + " | Out Ch: " + juce::String(activeCh) + " | RMS: " + juce::String(rms, 1) + " dB",
        juce::dontSendNotification);
}

void AeroSphereAIMasterAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0d131a));
    g.setColour(juce::Colour(0xff182430));
    g.fillRect(0, 0, getWidth(), 44);

    g.setColour(juce::Colours::white);
    g.setFont(juce::Font(16.0f, juce::Font::bold));
    g.drawText("AEROSPHERE 16D AI MASTER  |  LOW-VOL LIFT & PHONE FULL  |  16 CH", 14, 0, getWidth() - 28, 44,
               juce::Justification::centredLeft);
}

void AeroSphereAIMasterAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(42);

    auto topRow = area.removeFromTop(62);
    auto leftBox = topRow.removeFromLeft(topRow.getWidth() / 2).reduced(4);
    modelLabel.setBounds(leftBox.removeFromTop(20));
    aiModelBox.setBounds(leftBox);

    auto rightBox = topRow.reduced(4);
    formatLabel.setBounds(rightBox.removeFromTop(20));
    formatBox.setBounds(rightBox);

    auto statusRow = area.removeFromTop(36);
    listenThenMasterButton.setBounds(statusRow.removeFromRight(185).reduced(2));
    aiStatusLabel.setBounds(statusRow.reduced(2));

    area.removeFromTop(6);
    const int colW = area.getWidth() / 4;
    juce::Slider* sliders[] = { &upLiftSlider, &spread16DSlider, &leftThickSlider, &volTrimSlider };
    juce::Label* labels[] = { &upLiftLabel, &spread16DLabel, &leftThickLabel, &volTrimLabel };

    for (int i = 0; i < 4; ++i)
    {
        auto col = area.removeFromLeft(colW).reduced(4);
        labels[i]->setBounds(col.removeFromTop(20));
        sliders[i]->setBounds(col);
    }
}
