/*
  ==============================================================================
    Superalloy 2 — PluginEditor.h
    A medium heat-tinted Inconel rectangle with one dropdown ("Metal"), the
    three-position "Gate" switch below it (Below / Onset / Past, laid out like
    Superalloy's Contour switch), a readout under the switch (the gate voltage
    for this metal and position, its distance from the Curie point, the 1:10
    step-up) and, top right, the two-position "Bypass" switch (Off / On).
  ==============================================================================
*/
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

class SuperalloyLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SuperalloyLookAndFeel();
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
};

//==============================================================================
// Segmented switch bound to a stepped parameter (a choice, or a bool for two
// segments). Segment i, counted from the left, selects value i.
class SegmentSwitch final : public juce::Component
{
public:
    SegmentSwitch (juce::RangedAudioParameter& param, juce::StringArray segmentLabels,
                   const juce::String& title, const juce::String& description);

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void select (int index);
    juce::Rectangle<float> segmentBounds (int index) const;

    juce::ParameterAttachment attachment;
    juce::StringArray labels;
    int current = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentSwitch)
};

//==============================================================================
// Read-only readout bound to the Metal and Gate parameters: shows the gate
// voltage, the distance from the Curie point and the step-up.
class GateReadout final : public juce::Component
{
public:
    GateReadout (juce::RangedAudioParameter& metalParam, juce::RangedAudioParameter& gateParam);
    void paint (juce::Graphics&) override;

private:
    juce::ParameterAttachment metalAttachment, gateAttachment;
    int metal = 0, position = 1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GateReadout)
};

//==============================================================================
class Superalloy2AudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit Superalloy2AudioProcessorEditor (Superalloy2AudioProcessor&);
    ~Superalloy2AudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kWidth = 560, kHeight = 300;

private:
    Superalloy2AudioProcessor& processorRef;
    SuperalloyLookAndFeel lnf;
    juce::Image background;
    juce::ComboBox metalBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    SegmentSwitch gateSwitch;
    GateReadout readout;
    SegmentSwitch bypass;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Superalloy2AudioProcessorEditor)
};
