#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <functional>
#include "BandEngine.h"

namespace PID
{
    juce::String band (int b, const char* name);   // e.g. "b1_freq"
    inline constexpr const char* phase = "phase";
    inline constexpr const char* lookahead = "lookahead";
    inline constexpr const char* mix = "mix";
    inline constexpr const char* output = "output";
}

class BandShaperProcessor;

struct PresetWriter
{
    BandShaperProcessor& p;
    void band (int b, const char* name, float value);   // b is 0-based
    void global (const char* name, float value);
};

struct FactoryPreset { const char* name; std::function<void (PresetWriter&)> apply; };
const std::vector<FactoryPreset>& factoryPresets();

class BandShaperProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    BandShaperProcessor();
    ~BandShaperProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void applyPreset (const FactoryPreset&);
    void resetAllToDefault();
    bs::BandParams bandParams (int b) const;
    bs::GlobalParams globalParams() const;
    double getRate() const noexcept { return rate; }
    float getMeterGr (int b) const noexcept { return engine.grDb[(size_t) b].load(); }
    float getMeterLevel (int b) const noexcept { return engine.levelDb[(size_t) b].load(); }
    bool hasSidechainSignal() const noexcept { return scActive.load(); }

    // A/B compare
    void storeAB (int slot);
    void recallAB (int slot);
    int currentAB = 0;

    // analyser taps (written by audio thread, read by the editor)
    static constexpr int anaSize = 8192;
    std::vector<float> anaPre, anaPost;
    std::atomic<int> anaWrite { 0 };

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override { engine.designPendingFirs(); }

    bs::Engine engine;
    double rate = 48000.0;
    int reportedLatency = -1;
    std::atomic<bool> scActive { false };
    juce::ValueTree abState[2];
    std::array<std::array<std::atomic<float>*, 20>, bs::kMaxBands> bandRaw {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandShaperProcessor)
};
