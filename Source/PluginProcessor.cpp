#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

//==============================================================================
// Pitch corrector
//==============================================================================
void BloodVoxProcessor::Corrector::prepare(double sampleRate)
{
    sr = sampleRate;
    std::fill(&ring[0][0], &ring[0][0] + 2 * kRing, 0.0f);
    std::fill(an, an + kAn, 0.0f);
    w = aw = counter = 0;
    phase = 0.0f;
    ratio = target = 1.0f;
}

void BloodVoxProcessor::Corrector::pushAnalysis(float x)
{
    an[aw] = x;
    aw = (aw + 1) & kAnMask;
}

float BloodVoxProcessor::Corrector::detectFrequency()
{
    constexpr int N = 1024;
    const int minLag = juce::jmax(2, (int) (sr / 800.0));
    const int maxLag = juce::jmin((int) (sr / 80.0), kAn - N - 2);
    const int total = N + maxLag;
    const int start = (aw - total + 2 * kAn) & kAnMask;

    for (int i = 0; i < total; ++i)
        tmp[i] = an[(start + i) & kAnMask];

    const float* cur = tmp + maxLag;

    float e0 = 0.0f;
    for (int i = 0; i < N; ++i)
        e0 += cur[i] * cur[i];

    if (e0 / (float) N < 1.0e-5f)
        return 0.0f; // too quiet, treat as unvoiced

    float best = 0.0f;
    for (int lag = minLag - 1; lag <= maxLag; ++lag)
    {
        const float* del = cur - lag;
        float c = 0.0f, e1 = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            c  += cur[i] * del[i];
            e1 += del[i] * del[i];
        }
        const float r = c / std::sqrt(e0 * e1 + 1.0e-9f);
        acf[lag] = r;
        best = juce::jmax(best, r);
    }

    if (best < 0.6f)
        return 0.0f;

    for (int lag = minLag; lag < maxLag; ++lag)
    {
        if (acf[lag] >= 0.9f * best && acf[lag] > acf[lag - 1] && acf[lag] >= acf[lag + 1])
        {
            const float a = acf[lag - 1], b = acf[lag], c = acf[lag + 1];
            const float den = a - 2.0f * b + c;
            const float shift = std::abs(den) > 1.0e-9f ? 0.5f * (a - c) / den : 0.0f;
            return (float) sr / ((float) lag + shift);
        }
    }
    return 0.0f;
}

float BloodVoxProcessor::Corrector::read(int ch, float delay) const
{
    const float pos = (float) w - delay;
    const int i0 = (int) std::floor(pos);
    const float fr = pos - (float) i0;
    const float a = ring[ch][i0 & kMask];
    const float b = ring[ch][(i0 + 1) & kMask];
    return a + fr * (b - a);
}

void BloodVoxProcessor::Corrector::process(float inL, float inR, float& outL, float& outR)
{
    ring[0][w] = inL;
    ring[1][w] = inR;

    float p2 = phase + 0.5f;
    if (p2 >= 1.0f) p2 -= 1.0f;

    const float g1 = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * phase);
    const float g2 = 1.0f - g1;
    const float d1 = phase * kWin + 1.0f;
    const float d2 = p2 * kWin + 1.0f;
    const float dHalf = kWin * 0.5f + 1.0f;

    // When the note is already in tune, use a clean delayed copy to avoid comb filtering.
    const float shift = juce::jlimit(0.0f, 1.0f, (std::abs(ratio - 1.0f) - 0.002f) / 0.01f);

    float o[2];
    for (int ch = 0; ch < 2; ++ch)
    {
        const float wet = g1 * read(ch, d1) + g2 * read(ch, d2);
        const float dry = read(ch, dHalf);
        o[ch] = dry + shift * (wet - dry);
    }

    phase += (1.0f - ratio) / kWin;
    phase -= std::floor(phase);
    w = (w + 1) & kMask;

    outL = o[0];
    outR = o[1];
}

static float snapRatio(float freq, int key, int scale, float amount)
{
    static const int major[7] { 0, 2, 4, 5, 7, 9, 11 };
    static const int minor[7] { 0, 2, 3, 5, 7, 8, 10 };
    const int* mask = scale == 1 ? major : minor;

    const float midi = 69.0f + 12.0f * std::log2(freq / 440.0f);
    const int base = (int) std::lround(midi);

    float bestNote = (float) base;
    float bestDist = 1.0e9f;
    for (int n = base - 6; n <= base + 6; ++n)
    {
        const int pc = ((n - key) % 12 + 12) % 12;
        bool ok = (scale == 0);
        if (! ok)
            for (int k = 0; k < 7; ++k)
                if (mask[k] == pc)
                    ok = true;

        if (ok)
        {
            const float d = std::abs(midi - (float) n);
            if (d < bestDist)
            {
                bestDist = d;
                bestNote = (float) n;
            }
        }
    }

    const float targetMidi = midi + (bestNote - midi) * amount;
    return juce::jlimit(0.5f, 2.0f, std::pow(2.0f, (targetMidi - midi) / 12.0f));
}

//==============================================================================
// Processor
//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout BloodVoxProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "key", 1 }, "Key",
        juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "scale", 1 }, "Scale",
        juce::StringArray { "Chromatic", "Major", "Minor" }, 2));

    auto f = [&p](const char* id, const char* name, float lo, float hi, float def)
    {
        p.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float>(lo, hi), def));
    };

    f("tuneAmt",    "Tune Amount", 0.0f, 1.0f, 1.0f);
    f("tuneSpeed",  "Tune Speed",  0.0f, 1.0f, 0.85f);
    f("grit",       "Blood Drive", 0.0f, 1.0f, 0.15f);
    f("width",      "Width",       0.0f, 1.0f, 0.20f);
    f("delayMix",   "Delay Mix",   0.0f, 1.0f, 0.15f);
    f("delayFb",    "Delay Feedback", 0.0f, 0.9f, 0.30f);
    f("reverbMix",  "Reverb Mix",  0.0f, 1.0f, 0.15f);
    f("reverbSize", "Reverb Size", 0.0f, 1.0f, 0.40f);
    f("outGain",    "Output",      -12.0f, 12.0f, 0.0f);

    return { p.begin(), p.end() };
}

BloodVoxProcessor::BloodVoxProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout())
{
}

bool BloodVoxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void BloodVoxProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock,
                                  (juce::uint32) getTotalNumOutputChannels() };

    using Coeffs = juce::dsp::IIR::Coefficients<float>;
    hp.prepare(spec);
    peakMud.prepare(spec);
    peakPres.prepare(spec);
    shelfAir.prepare(spec);
    *hp.state       = *Coeffs::makeHighPass(sampleRate, 120.0f);
    *peakMud.state  = *Coeffs::makePeakFilter(sampleRate, 300.0f, 1.0f, juce::Decibels::decibelsToGain(-2.0f));
    *peakPres.state = *Coeffs::makePeakFilter(sampleRate, 4000.0f, 1.0f, juce::Decibels::decibelsToGain(3.0f));
    *shelfAir.state = *Coeffs::makeHighShelf(sampleRate, 10000.0f, 0.707f, juce::Decibels::decibelsToGain(4.0f));

    comp.prepare(spec);
    comp.setThreshold(-20.0f);
    comp.setRatio(4.0f);
    comp.setAttack(5.0f);
    comp.setRelease(80.0f);

    chorus.prepare(spec);
    chorus.setRate(0.8f);
    chorus.setDepth(0.25f);
    chorus.setCentreDelay(7.0f);
    chorus.setFeedback(0.0f);

    reverb.prepare(spec);

    for (auto& b : delayBuf)
        b.assign((size_t) (sampleRate * 3.0) + 8, 0.0f);
    fbLp[0] = fbLp[1] = 0.0f;
    delayWrite = 0;

    corr.prepare(sampleRate);
    setLatencySamples((int) (Corrector::kWin * 0.5f));
}

void BloodVoxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin(buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear(c, 0, n);
    if (numCh == 0)
        return;

    auto get = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };

    // ---- 1. pitch correction ----
    {
        const int key = (int) get("key");
        const int scale = (int) get("scale");
        const float amt = get("tuneAmt");
        const float tau = juce::jmap(get("tuneSpeed"), 0.25f, 0.001f);
        const float coef = 1.0f - std::exp(-1.0f / (tau * (float) sr));

        float* L = buffer.getWritePointer(0);
        float* R = numCh > 1 ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < n; ++i)
        {
            const float inL = L[i];
            const float inR = R ? R[i] : inL;

            corr.pushAnalysis(0.5f * (inL + inR));
            if (++corr.counter >= Corrector::kHop)
            {
                corr.counter = 0;
                float f = amt > 0.001f ? corr.detectFrequency() : 0.0f;
                corr.target = f > 0.0f ? snapRatio(f, key, scale, amt) : 1.0f;
            }
            corr.ratio += (corr.target - corr.ratio) * coef;

            float oL, oR;
            corr.process(inL, inR, oL, oR);
            L[i] = oL;
            if (R) R[i] = oR;
        }
    }

    // ---- 2. EQ + compressor ----
    juce::dsp::AudioBlock<float> block(buffer);
    juce::dsp::ProcessContextReplacing<float> ctx(block);
    hp.process(ctx);
    peakMud.process(ctx);
    peakPres.process(ctx);
    shelfAir.process(ctx);
    comp.process(ctx);

    // ---- 3. Blood Drive (distortion) ----
    {
        const float mix = get("grit");
        if (mix > 0.0f)
            for (int ch = 0; ch < numCh; ++ch)
            {
                float* d = buffer.getWritePointer(ch);
                for (int i = 0; i < n; ++i)
                {
                    const float wet = std::tanh(3.0f * d[i]) * 0.7f;
                    d[i] += (wet - d[i]) * mix;
                }
            }
    }

    // ---- 4. chorus ----
    chorus.setMix(get("width"));
    chorus.process(ctx);

    // ---- 5. delay (1/8 dotted, tempo synced) ----
    {
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm())
                    bpm = *b;

        const int size = (int) delayBuf[0].size();
        const float delaySamples = juce::jlimit(
            1.0f, (float) (size - 4), (float) (60.0 / juce::jmax(20.0, bpm) * 0.75 * sr));
        const float fb = get("delayFb");
        const float dMix = get("delayMix");

        for (int ch = 0; ch < numCh; ++ch)
        {
            float* d = buffer.getWritePointer(ch);
            auto& buf = delayBuf[(size_t) ch];
            int w = delayWrite;
            for (int i = 0; i < n; ++i)
            {
                float rp = (float) w - delaySamples;
                if (rp < 0.0f) rp += (float) size;
                const int i0 = juce::jmin((int) rp, size - 1);
                const float fr = rp - (float) i0;
                const int i1 = (i0 + 1 >= size) ? 0 : i0 + 1;
                const float wet = buf[(size_t) i0] + fr * (buf[(size_t) i1] - buf[(size_t) i0]);

                fbLp[ch] += 0.35f * (wet - fbLp[ch]); // darken the repeats
                buf[(size_t) w] = d[i] + fbLp[ch] * fb;
                d[i] += wet * dMix;

                if (++w >= size) w = 0;
            }
        }
        delayWrite = (delayWrite + n) % size;
    }

    // ---- 6. reverb ----
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = get("reverbSize");
        rp.damping = 0.7f; // dark tone
        rp.wetLevel = get("reverbMix") * 0.4f;
        rp.dryLevel = 1.0f;
        rp.width = 1.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters(rp);
        reverb.process(ctx);
    }

    // ---- 7. output gain (+3 dB makeup) and safety clip ----
    const float g = juce::Decibels::decibelsToGain(get("outGain") + 3.0f);
    for (int ch = 0; ch < numCh; ++ch)
    {
        float* d = buffer.getWritePointer(ch);
        for (int i = 0; i < n; ++i)
            d[i] = juce::jlimit(-1.0f, 1.0f, d[i] * g);
    }
}

juce::AudioProcessorEditor* BloodVoxProcessor::createEditor()
{
    return new BloodVoxEditor(*this);
}

void BloodVoxProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void BloodVoxProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BloodVoxProcessor();
}
