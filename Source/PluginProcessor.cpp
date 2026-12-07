#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
const char* const kBandIds[20] = { "on", "shape", "freq", "width", "thresh", "ratio", "range", "knee", "attack", "release",
                                   "gain", "mode", "dir", "stereo", "link", "sc", "scfree", "scfreq", "scwidth", "solo" };
const float kDefaultFreqs[bs::kMaxBands] = { 80.0f, 250.0f, 800.0f, 2500.0f, 6000.0f, 12000.0f };

NormalisableRange<float> logRange (float lo, float hi, float step = 0.0f)
{
    NormalisableRange<float> r (lo, hi, step);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return r;
}
String hz (float v) { return v >= 1000.0f ? String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : String ((int) std::round (v)) + " Hz"; }
String db (float v, int d = 1) { return (v > 0 ? "+" : "") + String (v, d) + " dB"; }
}

String PID::band (int b, const char* name) { return "b" + String (b + 1) + "_" + name; }

void PresetWriter::band (int b, const char* name, float value)
{
    if (auto* prm = p.apvts.getParameter (PID::band (b, name)))
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}
void PresetWriter::global (const char* name, float value)
{
    if (auto* prm = p.apvts.getParameter (name))
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

const std::vector<FactoryPreset>& factoryPresets()
{
    using W = PresetWriter;
    // shape 0 bell / 1 low / 2 high, mode 0 comp / 1 exp, dir 0 down / 1 up, stereo 0 st / 1 mid / 2 side
    auto band = [] (W& w, int b, int shape, float f, float width, float thr, float ratio, float range,
                    float att, float rel, int mode = 0, int dir = 0)
    {
        w.band (b, "on", 1); w.band (b, "shape", (float) shape); w.band (b, "freq", f); w.band (b, "width", width);
        w.band (b, "thresh", thr); w.band (b, "ratio", ratio); w.band (b, "range", range);
        w.band (b, "attack", att); w.band (b, "release", rel); w.band (b, "mode", (float) mode); w.band (b, "dir", (float) dir);
    };
    static const std::vector<FactoryPreset> p {
        { "Init",                          [] (W&) {} },
        { "Vocal: De-Esser",               [band] (W& w) { band (w, 0, 0, 7000, 1.2f, -30, 6, 10, 1, 60); } },
        { "Vocal: Tame Box & Harshness",   [band] (W& w) { band (w, 0, 0, 400, 1.0f, -28, 3, 6, 10, 150); band (w, 1, 0, 3500, 1.0f, -30, 4, 6, 3, 80); } },
        { "Bass: Tighten Low End",         [band] (W& w) { band (w, 0, 1, 120, 1, -24, 4, 8, 10, 120); } },
        { "808: Control Boom",             [band] (W& w) { band (w, 0, 1, 90, 1, -18, 6, 6, 5, 150); band (w, 1, 0, 200, 1.5f, -24, 3, 4, 10, 120); } },
        { "Drums: Bus Punch",              [band] (W& w) { band (w, 0, 0, 80, 1.5f, -20, 1.5f, 4, 5, 80, 1, 1); band (w, 1, 0, 3000, 2, -26, 3, 5, 5, 100); } },
        { "Mix Bus: 3-Band Glue",          [band] (W& w) { band (w, 0, 1, 150, 1, -20, 2, 3, 30, 250); band (w, 1, 0, 1200, 3, -22, 1.8f, 3, 20, 200);
                                                           band (w, 2, 2, 6000, 1, -24, 2, 3, 15, 180); w.global (PID::lookahead, 2); } },
        { "Upward: Lift Quiet Detail",     [band] (W& w) { band (w, 0, 0, 2500, 2.5f, -35, 2, 6, 5, 200, 0, 1); } },
        { "Expander: Remove Rumble",       [band] (W& w) { band (w, 0, 1, 60, 1, -40, 3, 18, 2, 100, 1, 0); } },
        { "Sidechain: Duck Bass (ext.)",   [band] (W& w) { band (w, 0, 1, 150, 1, -30, 8, 12, 2, 120); w.band (0, "sc", 1); } },
        { "Stereo: Calm Harsh Sides",      [band] (W& w) { band (w, 0, 0, 4000, 2, -30, 4, 6, 5, 100); w.band (0, "stereo", 2); } },
        { "Master: Linear-Phase Sparkle",  [band] (W& w) { band (w, 0, 2, 10000, 1, -30, 1.3f, 3, 10, 150, 1, 1); w.global (PID::phase, 1); } },
    };
    return p;
}

BandShaperProcessor::BandShaperProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)
                                       .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      anaPre ((size_t) anaSize, 0.0f), anaPost ((size_t) anaSize, 0.0f),
      apvts (*this, &undo, "STATE", createLayout())
{
    for (int b = 0; b < bs::kMaxBands; ++b)
        for (int k = 0; k < 20; ++k)
            bandRaw[(size_t) b][(size_t) k] = apvts.getRawParameterValue (PID::band (b, kBandIds[k]));
    startTimerHz (20);
}

AudioProcessorValueTreeState::ParameterLayout BandShaperProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto attr = [] (std::function<String (float)> f) { return AudioParameterFloatAttributes().withStringFromValueFunction ([f] (float v, int) { return f (v); }); };
    auto ms = [] (float v) { return v < 10 ? String (v, 2) + " ms" : (v < 1000 ? String (v, 0) + " ms" : String (v / 1000.0f, 2) + " s"); };

    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        auto grp = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b + 1), "Band " + String (b + 1), " | ");
        const String n = "Band " + String (b + 1) + " ";
        auto f = [&] (const char* id, const String& name, NormalisableRange<float> r, float def, std::function<String (float)> fmt)
        { grp->addChild (std::make_unique<AudioParameterFloat> (ParameterID { PID::band (b, id), 1 }, n + name, r, def, attr (fmt))); };
        auto c = [&] (const char* id, const String& name, StringArray items, int def)
        { grp->addChild (std::make_unique<AudioParameterChoice> (ParameterID { PID::band (b, id), 1 }, n + name, items, def)); };
        auto t = [&] (const char* id, const String& name, bool def)
        { grp->addChild (std::make_unique<AudioParameterBool> (ParameterID { PID::band (b, id), 1 }, n + name, def)); };

        t ("on", "On", false);
        c ("shape", "Shape", { "Bell", "Low", "High" }, b == 0 ? 1 : (b == bs::kMaxBands - 1 ? 2 : 0));
        f ("freq", "Frequency", logRange (20, 20000), kDefaultFreqs[b], hz);
        f ("width", "Width", logRange (0.1f, 6.0f), 1.0f, [] (float v) { return String (v, 2) + " oct"; });
        f ("thresh", "Threshold", NormalisableRange<float> (-60, 0, 0.1f), -24, [] (float v) { return String (v, 1) + " dB"; });
        f ("ratio", "Ratio", [] { NormalisableRange<float> r (1, 100, 0.01f); r.setSkewForCentre (4); return r; }(), 4,
           [] (float v) { return v >= 99.9f ? String (CharPointer_UTF8 ("\xe2\x88\x9e:1")) : String (v, v < 10 ? 2 : 1) + ":1"; });
        f ("range", "Range", NormalisableRange<float> (0, 30, 0.1f), 12, [] (float v) { return String (v, 1) + " dB"; });
        f ("knee", "Knee", NormalisableRange<float> (0, 24, 0.1f), 6, [] (float v) { return String (v, 1) + " dB"; });
        f ("attack", "Attack", logRange (0.05f, 250), 10, ms);
        f ("release", "Release", logRange (5, 2500), 150, ms);
        f ("gain", "Gain", NormalisableRange<float> (-30, 30, 0.01f), 0, [] (float v) { return db (v, 2); });
        c ("mode", "Mode", { "Compress", "Expand" }, 0);
        c ("dir", "Direction", { "Downward", "Upward" }, 0);
        c ("stereo", "Stereo", { "Stereo", "Mid", "Side", "Left", "Right" }, 0);
        f ("link", "Stereo Link", NormalisableRange<float> (0, 100, 0.1f), 100, [] (float v) { return String (v, 0) + "%"; });
        c ("sc", "Sidechain", { "Internal", "External" }, 0);
        t ("scfree", "SC Free", false);
        f ("scfreq", "SC Frequency", logRange (20, 20000), kDefaultFreqs[b], hz);
        f ("scwidth", "SC Width", logRange (0.1f, 6.0f), 1.0f, [] (float v) { return String (v, 2) + " oct"; });
        t ("solo", "Solo", false);
        l.add (std::move (grp));
    }
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { PID::phase, 1 }, "Processing", StringArray { "Dynamic Phase", "Linear Phase" }, 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { PID::lookahead, 1 }, "Lookahead", NormalisableRange<float> (0, bs::kMaxLookaheadMs, 0.1f), 0,
                                                  attr ([] (float v) { return String (v, 1) + " ms"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { PID::mix, 1 }, "Mix", NormalisableRange<float> (0, 200, 0.1f), 100,
                                                  attr ([] (float v) { return String (v, 0) + "%"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { PID::output, 1 }, "Output", NormalisableRange<float> (-24, 24, 0.01f), 0,
                                                  attr ([] (float v) { return db (v); })));
    return l;
}

bool BandShaperProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != AudioChannelSet::stereo() && sc != AudioChannelSet::mono()) return false;
    }
    return true;
}

bs::BandParams BandShaperProcessor::bandParams (int b) const
{
    const auto& r = bandRaw[(size_t) b];
    auto v = [&r] (int k) { return r[(size_t) k]->load(); };
    bs::BandParams p;
    p.on = v (0) > 0.5f; p.shape = (int) v (1); p.freq = v (2); p.width = v (3);
    p.threshold = v (4); p.ratio = v (5); p.range = v (6); p.knee = v (7);
    p.attackMs = v (8); p.releaseMs = v (9); p.gain = v (10);
    p.mode = (int) v (11); p.dir = (int) v (12); p.stereo = (int) v (13); p.link = v (14);
    p.extSidechain = v (15) > 0.5f; p.scFree = v (16) > 0.5f; p.scFreq = v (17); p.scWidth = v (18); p.solo = v (19) > 0.5f;
    return p;
}

bs::GlobalParams BandShaperProcessor::globalParams() const
{
    bs::GlobalParams g;
    g.phase = (int) apvts.getRawParameterValue (PID::phase)->load();
    g.lookaheadMs = apvts.getRawParameterValue (PID::lookahead)->load();
    g.mix = apvts.getRawParameterValue (PID::mix)->load();
    g.outputDb = apvts.getRawParameterValue (PID::output)->load();
    return g;
}

void BandShaperProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rate = sampleRate;
    std::array<bs::BandParams, bs::kMaxBands> bp;
    for (int b = 0; b < bs::kMaxBands; ++b) bp[(size_t) b] = bandParams (b);
    const auto g = globalParams();
    engine.setParams (bp, g);
    engine.prepare (sampleRate, samplesPerBlock);
    engine.setParams (bp, g);
    reportedLatency = engine.latencySamples();
    setLatencySamples (reportedLatency);
}

void BandShaperProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    auto mainIn = getBusBuffer (buffer, true, 0);
    const int n = buffer.getNumSamples(), nCh = std::min (2, mainIn.getNumChannels());
    if (nCh == 0 || n == 0) return;

    std::array<bs::BandParams, bs::kMaxBands> bp;
    for (int b = 0; b < bs::kMaxBands; ++b) bp[(size_t) b] = bandParams (b);
    const auto g = globalParams();
    engine.setParams (bp, g);
    const int lat = engine.latencySamples();
    if (lat != reportedLatency) { reportedLatency = lat; setLatencySamples (lat); }

    // analyser: input tap
    int w = anaWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
        anaPre[(size_t) ((w + i) & (anaSize - 1))] = nCh > 1 ? 0.5f * (mainIn.getSample (0, i) + mainIn.getSample (1, i)) : mainIn.getSample (0, i);

    const float* scPtr[2] { nullptr, nullptr };
    int scCh = 0;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        scCh = std::min (2, sc.getNumChannels());
        for (int c = 0; c < scCh; ++c) scPtr[c] = sc.getReadPointer (c);
    }
    scActive.store (scCh > 0);

    float* io[2] { mainIn.getWritePointer (0), mainIn.getWritePointer (nCh > 1 ? 1 : 0) };
    engine.process (io, nCh, scCh > 0 ? scPtr : nullptr, scCh, n);

    for (int i = 0; i < n; ++i)
        anaPost[(size_t) ((w + i) & (anaSize - 1))] = nCh > 1 ? 0.5f * (io[0][i] + io[1][i]) : io[0][i];
    anaWrite.store ((w + n) & (anaSize - 1), std::memory_order_release);

    for (int c = nCh; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
}

void BandShaperProcessor::resetAllToDefault()
{
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<RangedAudioParameter*> (prm))
            p->setValueNotifyingHost (p->getDefaultValue());
}

void BandShaperProcessor::applyPreset (const FactoryPreset& preset)
{
    undo.beginNewTransaction ("Preset");
    resetAllToDefault();
    PresetWriter w { *this };
    preset.apply (w);
}

void BandShaperProcessor::storeAB (int slot) { abState[slot] = apvts.copyState(); }
void BandShaperProcessor::recallAB (int slot)
{
    storeAB (currentAB);
    if (abState[slot].isValid())
    {
        undo.beginNewTransaction ("A/B");
        apvts.replaceState (abState[slot].createCopy());
    }
    currentAB = slot;
}

void BandShaperProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void BandShaperProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* BandShaperProcessor::createEditor() { return new BandShaperEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BandShaperProcessor(); }
