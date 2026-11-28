/*
  ==============================================================================
    Superalloy 2 — PluginProcessor.cpp
  ==============================================================================
*/
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <map>
#include <mutex>

using namespace superalloy;

//==============================================================================
juce::StringArray Superalloy2AudioProcessor::metalNames()
{
    juce::StringArray names;
    for (const auto& m : kMetals)
        names.add (juce::String::fromUTF8 (m.menuName));
    return names;
}

juce::StringArray Superalloy2AudioProcessor::positionNames()
{
    juce::StringArray names;
    for (const char* n : field::kPositionNames)
        names.add (n);
    return names;
}

juce::String Superalloy2AudioProcessor::gateText (int metalIndex, int position)
{
    metalIndex = juce::jlimit (0, kNumMetals - 1, metalIndex);
    if (! field::isGated (metalIndex))
        return "NOT GATED";
    const double kv = field::gateVolts (metalIndex, position) / 1000.0;
    return (kv < 0.0 ? juce::String::fromUTF8 ("\xE2\x88\x92") : juce::String ("+"))   // true minus sign
         + juce::String (std::abs (kv), 2) + " kV";
}

juce::String Superalloy2AudioProcessor::curieText (int metalIndex, int position)
{
    if (! field::isGated (juce::jlimit (0, kNumMetals - 1, metalIndex)))
        return {};
    const double k = field::kelvinAboveCurie (position);
    return juce::String (std::abs (k), 2) + (k >= 0.0 ? " K ABOVE CURIE" : " K PAST CURIE");
}

juce::AudioProcessorValueTreeState::ParameterLayout Superalloy2AudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "metal", 1 },
                                                              "Metal", metalNames(), kDefaultMetal));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "gate", 1 },
                                                              "Gate", positionNames(), field::kDefaultPosition));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 },
                                                            "Bypass", false));
    return layout;
}

Superalloy2AudioProcessor::Superalloy2AudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Superalloy2", createLayout())
{
    metalParam = apvts.getRawParameterValue ("metal");
    gateParam = apvts.getRawParameterValue ("gate");
    bypassRaw = apvts.getRawParameterValue ("bypass");
    bypassParameter = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
    jassert (bypassParameter != nullptr);
}

//==============================================================================
// Design data depends only on the internal sample rate: computed once, shared.
std::shared_ptr<const MetalBank> Superalloy2AudioProcessor::bankForRate (double sampleRate)
{
    static std::mutex lock;
    static std::map<double, std::shared_ptr<const MetalBank>> cache;
    const std::lock_guard<std::mutex> guard (lock);
    if (auto it = cache.find (sampleRate); it != cache.end())
        return it->second;
    auto b = std::make_shared<MetalBank>();
    b->prepare (sampleRate);
    cache[sampleRate] = b;
    return b;
}

// Smallest power-of-two factor that lifts the host rate to ≥ 170 kHz, 4× at most:
// 44.1 / 48 kHz → 4×, 88.2 / 96 kHz → 2×, 176.4 kHz and above → none.
// (Rates below 44.1 kHz run at 4×, internally below 176.4 kHz.)
int Superalloy2AudioProcessor::oversamplingLog2For (double sampleRate) noexcept
{
    int k = 0;
    while (k < 2 && sampleRate * (double) (1 << k) < 170000.0)
        ++k;
    return k;
}

void Superalloy2AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numCh = juce::jmax (1, getTotalNumOutputChannels());
    maxBlock = juce::jmax (1, samplesPerBlock);
    osLog2 = oversamplingLog2For (sampleRate);

    oversampler.reset();
    latency = 0;
    if (osLog2 > 0)
    {
        // Linear-phase half-band FIR stages: a pure delay in the passband, no phase change.
        //  • first stage (next to the host rate): transition width 0.045 → flat to
        //    0.455·fs (20.07 kHz at 44.1 kHz); anything folded back lands above that
        //  • second stage: images are far away, wide transition
        //  • stopbands −120 dB or deeper (equiripple: passband ripple ≈ 1e-5 dB)
        // The total latency must be a whole number of host samples WITHOUT JUCE's
        // fractional-delay compensation (a Thiran all-pass, which bends the phase near
        // the top of the band). Stage 2's latency is whole only when its up and down
        // filters differ in length by one step, so its down filter is made a little
        // deeper until the sum comes out whole.
        for (int extra = 0; extra <= 40; ++extra)
        {
            auto os = std::make_unique<juce::dsp::Oversampling<double>> ((size_t) numCh);
            for (int k = 0; k < osLog2; ++k)
            {
                const float tw = k == 0 ? 0.045f : 0.15f;
                const float down = k == osLog2 - 1 && k > 0 ? -120.0f - (float) extra : -120.0f;
                os->addOversamplingStage (juce::dsp::Oversampling<double>::filterHalfBandFIREquiripple,
                                          tw, -120.0f, tw, down);
            }
            os->setUsingIntegerLatency (false);
            const double l = os->getLatencyInSamples();
            oversampler = std::move (os);
            if (std::abs (l - std::round (l)) < 1.0e-9)
                break;
        }
        jassert (std::abs (oversampler->getLatencyInSamples() - std::round (oversampler->getLatencyInSamples())) < 1.0e-9);
        oversampler->initProcessing ((size_t) maxBlock);
        latency = (int) std::lround (oversampler->getLatencyInSamples());
    }

    bank = bankForRate (sampleRate * (double) (1 << osLog2));
    const int metal = juce::jlimit (0, kNumMetals - 1, (int) std::lround (metalParam->load()));
    const int position = field::clampPosition ((int) std::lround (gateParam->load()));
    channels.assign ((size_t) numCh, Channel2 {});
    for (auto& c : channels)
        c.prepare (*bank, metal, position);

    wet.setSize (numCh, maxBlock, false, true, false);
    dry.setSize (numCh, maxBlock, false, true, false);
    dryDelay.assign ((size_t) numCh, std::vector<double> ((size_t) juce::jmax (1, latency), 0.0));
    delayPos = 0;

    bypassLen = juce::jmax (1, (int) std::lround (Channel2::kCrossfadeSeconds * sampleRate));
    bypassTarget = bypassRaw->load() >= 0.5f;
    bypassMix = bypassTarget ? 1.0 : 0.0;
    bypassPos = -1;

    setLatencySamples (latency);
}

void Superalloy2AudioProcessor::releaseResources() {}

void Superalloy2AudioProcessor::reset()
{
    for (auto& c : channels)
        c.reset();
    if (oversampler != nullptr)
        oversampler->reset();
    for (auto& d : dryDelay)
        std::fill (d.begin(), d.end(), 0.0);
    delayPos = 0;
    bypassPos = -1;                                   // a reset settles any bypass fade
    bypassMix = bypassTarget ? 1.0 : 0.0;
}

bool Superalloy2AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

//==============================================================================
// wet/dry hold n input samples on entry; wet holds the output on return.
void Superalloy2AudioProcessor::processChunk (int numCh, int n, bool bypass)
{
    // 1) processed path, at the internal rate
    if (oversampler != nullptr)
    {
        juce::dsp::AudioBlock<double> block (wet.getArrayOfWritePointers(), (size_t) numCh, 0, (size_t) n);
        auto up = oversampler->processSamplesUp (block);
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& c = channels[(size_t) ch];
            double* d = up.getChannelPointer ((size_t) ch);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                d[i] = c.process (d[i]);
        }
        oversampler->processSamplesDown (block);
    }
    else
    {
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& c = channels[(size_t) ch];
            double* d = wet.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
                d[i] = c.process (d[i]);
        }
    }

    // 2) dry path, delayed by the latency (exact copies of the input samples)
    if (latency > 0)
    {
        int pos = delayPos;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& line = dryDelay[(size_t) ch];
            double* d = dry.getWritePointer (ch);
            pos = delayPos;
            for (int i = 0; i < n; ++i)
            {
                const double delayed = line[(size_t) pos];
                line[(size_t) pos] = d[i];
                d[i] = delayed;
                if (++pos == latency) pos = 0;
            }
        }
        delayPos = pos;
    }

    // 3) true bypass, one crossfade for all channels
    if (bypass != bypassTarget)
    {
        bypassTarget = bypass;
        bypassFrom = bypassMix;
        bypassPos = 0;
    }
    for (int i = 0; i < n; ++i)
    {
        double mix;
        if (bypassPos < 0)
            mix = bypassTarget ? 1.0 : 0.0;
        else
        {
            const double t = (double) (bypassPos + 1) / (double) bypassLen;
            bypassMix = bypassFrom + ((bypassTarget ? 1.0 : 0.0) - bypassFrom) * t;
            mix = bypassMix;
            if (++bypassPos >= bypassLen) { bypassPos = -1; bypassMix = mix = bypassTarget ? 1.0 : 0.0; }
        }
        for (int ch = 0; ch < numCh; ++ch)
        {
            double* w = wet.getWritePointer (ch);
            const double x = dry.getSample (ch, i);
            if (mix >= 1.0)      w[i] = x;                        // settled bypass: exactly the (delayed) input
            else if (mix > 0.0)  w[i] = w[i] + mix * (x - w[i]);
        }
    }
}

template <typename Sample>
void Superalloy2AudioProcessor::processSamples (juce::AudioBuffer<Sample>& buffer, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), (int) channels.size());
    const int total = buffer.getNumSamples();
    const int metal = juce::jlimit (0, kNumMetals - 1, (int) std::lround (metalParam->load()));
    const int position = field::clampPosition ((int) std::lround (gateParam->load()));
    const bool bypass = forceBypass || bypassRaw->load() >= 0.5f;

    for (auto& c : channels)
        c.select (metal, position);                   // seamless: 40 ms crossfade inside

    for (int start = 0; start < total; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - start);
        for (int ch = 0; ch < numCh; ++ch)
        {
            const Sample* src = buffer.getReadPointer (ch, start);
            double* w = wet.getWritePointer (ch);
            double* d = dry.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
                w[i] = d[i] = (double) src[i];
        }
        processChunk (numCh, n, bypass);
        for (int ch = 0; ch < numCh; ++ch)
        {
            Sample* dst = buffer.getWritePointer (ch, start);
            const double* w = wet.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
                dst[i] = (Sample) w[i];
        }
    }

    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, total);
}

void Superalloy2AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    processSamples (buffer, false);
}

void Superalloy2AudioProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&)
{
    processSamples (buffer, false);
}

void Superalloy2AudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    processSamples (buffer, true);
}

void Superalloy2AudioProcessor::processBlockBypassed (juce::AudioBuffer<double>& buffer, juce::MidiBuffer&)
{
    processSamples (buffer, true);
}

//==============================================================================
juce::AudioProcessorEditor* Superalloy2AudioProcessor::createEditor()
{
    return new Superalloy2AudioProcessorEditor (*this);
}

void Superalloy2AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void Superalloy2AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            // A parameter missing from the saved state (a v0.1 session has no Gate) takes
            // its default, so old sessions recall exactly as saved (Gate = Onset). JUCE's
            // replaceState would otherwise keep whatever value the instance had.
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (xml->getChildByAttribute ("id", rp->paramID) == nullptr)
                        rp->setValueNotifyingHost (rp->getDefaultValue());
        }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Superalloy2AudioProcessor();
}
