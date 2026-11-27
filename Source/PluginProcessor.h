#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>

class BloodVoxProcessor : public juce::AudioProcessor
{
public:
    BloodVoxProcessor();
    ~BloodVoxProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BLOOD VOX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

private:
    // Simple pitch corrector: autocorrelation detector + two-tap delay-line shifter.
    struct Corrector
    {
        static constexpr int kRing = 8192;
        static constexpr int kMask = kRing - 1;
        static constexpr int kAn = 4096;
        static constexpr int kAnMask = kAn - 1;
        static constexpr int kHop = 512;
        static constexpr float kWin = 1536.0f;

        void prepare(double sampleRate);
        void pushAnalysis(float x);
        float detectFrequency();
        void process(float inL, float inR, float& outL, float& outR);
        float read(int ch, float delay) const;

        float ring[2][kRing] {};
        float an[kAn] {};
        float tmp[kAn] {};
        float acf[kAn] {};
        int w = 0, aw = 0, counter = 0;
        float phase = 0.0f, ratio = 1.0f, target = 1.0f;
        double sr = 44100.0;
    };

    using Filt = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                                juce::dsp::IIR::Coefficients<float>>;

    Corrector corr;
    Filt hp, peakMud, peakPres, shelfAir;
    juce::dsp::Compressor<float> comp;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Reverb reverb;

    std::array<std::vector<float>, 2> delayBuf;
    float fbLp[2] { 0.0f, 0.0f };
    int delayWrite = 0;
    double sr = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BloodVoxProcessor)
};
