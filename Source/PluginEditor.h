#pragma once
#include <JuceHeader.h>
#include <array>
#include "PluginProcessor.h"

class BloodVoxEditor : public juce::AudioProcessorEditor
{
public:
    explicit BloodVoxEditor(BloodVoxProcessor&);
    ~BloodVoxEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob(Knob& k, const juce::String& text, const juce::String& paramId);

    BloodVoxProcessor& proc;

    juce::ComboBox keyBox, scaleBox;
    std::array<Knob, 9> knobs;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BloodVoxEditor)
};
