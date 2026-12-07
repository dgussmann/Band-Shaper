#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

namespace ui
{
juce::Colour bandColour (int b);

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (13.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (13.0f, juce::Font::bold); }
    juce::Colour accent { 0xffff7a45 };
};

class SpectrumView : public juce::Component
{
public:
    explicit SpectrumView (BandShaperProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; hoverX = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void updateAnalyser();

    std::function<void (int)> onSelect;
    int selected = -1;
    int createBand (float freq, float gainDb);

private:
    float xOf (double f) const;
    double fOf (float x) const;
    float yOfDb (double db) const;
    double dbOfY (float y) const;
    float yOfAna (float db) const;
    int hitBand (juce::Point<float>) const;
    void setParam (int b, const char* id, float v);
    float getParam (int b, const char* id) const;

    BandShaperProcessor& proc;
    static constexpr int fftOrder = 12, fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> fftBuf, anaPreDb, anaPostDb;
    juce::Rectangle<float> plot;
    int hover = -1, dragging = -1;
    float hoverX = -1;
    juce::Point<float> dragStart; double dragF0 = 0, dragG0 = 0;
    static constexpr double fMin = 20.0, fMax = 20000.0, dbScale = 24.0;
};

struct Knob : public juce::Component
{
    Knob (const juce::String& name, bool bipolar = false);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
};
} // namespace ui

class BandShaperEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BandShaperEditor (BandShaperProcessor&);
    ~BandShaperEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void select (int band);
    void bindBand();
    void paintMeter (juce::Graphics&, juce::Rectangle<int>);

    BandShaperProcessor& proc;
    ui::Look look;
    ui::SpectrumView spectrum;
    int selected = -1;

    juce::ComboBox presets, phase;
    juce::TextButton abA { "A" }, abB { "B" }, undoBtn { "Undo" }, redoBtn { "Redo" };
    std::array<std::unique_ptr<juce::TextButton>, bs::kMaxBands> tabs;

    ui::Knob thresh { "THRESHOLD" }, ratio { "RATIO" }, range { "RANGE" }, knee { "KNEE" }, attack { "ATTACK" }, release { "RELEASE" },
             freq { "FREQUENCY" }, width { "WIDTH" }, gain { "GAIN", true }, link { "STEREO LINK" }, scFreq { "SC FREQ" }, scWidth { "SC WIDTH" },
             lookahead { "LOOKAHEAD" }, mix { "MIX" }, output { "OUTPUT", true };
    juce::ComboBox shape, mode, dir, stereo, sc;
    juce::Label shapeL, modeL, dirL, stereoL, scL, hint, scWarn;
    juce::ToggleButton scFree { "Free SC band" }, solo { "Solo" }, onBtn { "Band on" };

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SA>> bandSA, globalSA;
    std::vector<std::unique_ptr<CA>> bandCA;
    std::vector<std::unique_ptr<BA>> bandBA;
    std::unique_ptr<CA> phaseA;
    juce::Rectangle<int> meterArea, panelArea, globalArea;
    std::array<bool, bs::kMaxBands> lastOn {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandShaperEditor)
};
