#include "PluginEditor.h"

namespace
{
    const juce::Colour kBg    { 0xff120506 };
    const juce::Colour kGlow  { 0xff4a0a10 };
    const juce::Colour kBlood { 0xffc1121f };
    const juce::Colour kHot   { 0xffff3b3b };
    const juce::Colour kInk   { 0xfff3e6e3 };
}

BloodVoxEditor::BloodVoxEditor(BloodVoxProcessor& p)
    : AudioProcessorEditor(&p), proc(p)
{
    keyBox.addItemList({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList({ "Chromatic", "Major", "Minor" }, 1);
    addAndMakeVisible(keyBox);
    addAndMakeVisible(scaleBox);
    keyAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.apvts, "scale", scaleBox);

    for (auto* box : { &keyBox, &scaleBox })
    {
        box->setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1c0a0c));
        box->setColour(juce::ComboBox::textColourId, kInk);
        box->setColour(juce::ComboBox::outlineColourId, kBlood);
        box->setColour(juce::ComboBox::arrowColourId, kHot);
    }

    setupKnob(knobs[0], "Tune Amount",    "tuneAmt");
    setupKnob(knobs[1], "Tune Speed",     "tuneSpeed");
    setupKnob(knobs[2], "Blood Drive",    "grit");
    setupKnob(knobs[3], "Width",          "width");
    setupKnob(knobs[4], "Delay Mix",      "delayMix");
    setupKnob(knobs[5], "Delay Feedback", "delayFb");
    setupKnob(knobs[6], "Reverb Mix",     "reverbMix");
    setupKnob(knobs[7], "Reverb Size",    "reverbSize");
    setupKnob(knobs[8], "Output",         "outGain");

    setSize(640, 430);
}

void BloodVoxEditor::setupKnob(Knob& k, const juce::String& text, const juce::String& paramId)
{
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
    k.slider.setColour(juce::Slider::rotarySliderFillColourId, kBlood);
    k.slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xff3a1216));
    k.slider.setColour(juce::Slider::thumbColourId, kHot);
    k.slider.setColour(juce::Slider::textBoxTextColourId, kInk);
    k.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);

    k.label.setText(text, juce::dontSendNotification);
    k.label.setJustificationType(juce::Justification::centred);
    k.label.setColour(juce::Label::textColourId, kInk);

    addAndMakeVisible(k.slider);
    addAndMakeVisible(k.label);

    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        proc.apvts, paramId, k.slider);
}

void BloodVoxEditor::paint(juce::Graphics& g)
{
    g.fillAll(kBg);

    juce::ColourGradient glow(kGlow, (float) getWidth() * 0.5f, 0.0f,
                              kBg, (float) getWidth() * 0.5f, 220.0f, true);
    g.setGradientFill(glow);
    g.fillRect(getLocalBounds());

    g.setColour(kBlood);
    g.setFont(40.0f);
    g.drawText("BLOOD VOX", getLocalBounds().removeFromTop(60), juce::Justification::centred);

    // drips under the title
    for (int i = 0; i < 12; ++i)
    {
        const float x = 24.0f + (float) i * 52.0f;
        const float h = 12.0f + (float) ((i * 37) % 30);
        g.fillRect(x, 58.0f, 8.0f, h);
        g.fillEllipse(x - 1.0f, 58.0f + h - 4.0f, 10.0f, 10.0f);
    }
}

void BloodVoxEditor::resized()
{
    auto area = getLocalBounds().withTrimmedTop(105).reduced(16);

    auto top = area.removeFromTop(30);
    keyBox.setBounds(top.removeFromLeft(140));
    top.removeFromLeft(12);
    scaleBox.setBounds(top.removeFromLeft(140));

    area.removeFromTop(14);

    const int cols = 5;
    const int cw = area.getWidth() / cols;
    const int rh = area.getHeight() / 2;

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        const int row = (int) i / cols;
        const int col = (int) i % cols;
        juce::Rectangle<int> cell(area.getX() + col * cw, area.getY() + row * rh, cw, rh);
        knobs[i].label.setBounds(cell.removeFromTop(20));
        knobs[i].slider.setBounds(cell);
    }
}
