/*
  ==============================================================================
    Superalloy 2 — PluginProcessor.h
    Host rate → (oversample to ≥ 176.4 kHz) → Channel2 per channel → (back down)
    → true bypass (40 ms crossfade, dry path delayed by the reported latency).
    Parameters: Metal (15 choices), Gate (Below / Onset / Past), Bypass.
  ==============================================================================
*/
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Channel2.h"
#include <memory>
#include <vector>

class Superalloy2AudioProcessor final : public juce::AudioProcessor
{
public:
    Superalloy2AudioProcessor();
    ~Superalloy2AudioProcessor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    // Hosts normally drive bypass through getBypassParameter(); if one calls the
    // bypassed path anyway, the engine keeps running and the output crossfades to dry.
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter; }
    bool supportsDoublePrecisionProcessing() const override { return true; }

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Superalloy 2"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::StringArray metalNames();
    static juce::StringArray positionNames();               // Below, Onset, Past
    static juce::String gateText (int metalIndex, int position);    // e.g. "+27.25 kV"
    static juce::String curieText (int metalIndex, int position);   // e.g. "2.95 K ABOVE CURIE"
    int getOversamplingFactor() const noexcept { return 1 << osLog2; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static std::shared_ptr<const superalloy::MetalBank> bankForRate (double sampleRate);
    static int oversamplingLog2For (double sampleRate) noexcept;

    template <typename Sample>
    void processSamples (juce::AudioBuffer<Sample>& buffer, bool forceBypass);
    void processChunk (int numCh, int n, bool bypass);

    std::atomic<float>* metalParam = nullptr;
    std::atomic<float>* gateParam = nullptr;
    std::atomic<float>* bypassRaw = nullptr;
    juce::AudioParameterBool* bypassParameter = nullptr;
    std::shared_ptr<const superalloy::MetalBank> bank;
    std::vector<superalloy::Channel2> channels;

    // oversampling (none at 176.4 kHz and above)
    std::unique_ptr<juce::dsp::Oversampling<double>> oversampler;
    int osLog2 = 0, latency = 0, maxBlock = 0;
    juce::AudioBuffer<double> wet, dry;

    // dry path delayed by the latency, so bypass is time-aligned and bit-exact
    std::vector<std::vector<double>> dryDelay;
    int delayPos = 0;

    // true bypass: 40 ms crossfade at the host rate; settled = exactly dry or exactly wet
    bool bypassTarget = false;
    double bypassMix = 0.0, bypassFrom = 0.0;
    int bypassLen = 1, bypassPos = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Superalloy2AudioProcessor)
};
