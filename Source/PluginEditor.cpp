#include "PluginEditor.h"

using namespace juce;

namespace
{
const Colour kBg (0xff14161b), kPanel (0xff1c1f26), kGrid (0xff272b34), kText (0xffc9ced8), kDim (0xff7d8494);
}

namespace ui
{
Colour bandColour (int b)
{
    static const Colour c[bs::kMaxBands] { Colour (0xffff7a45), Colour (0xffffc23d), Colour (0xff6fdc6f),
                                           Colour (0xff3ec7e0), Colour (0xff8a93ff), Colour (0xffe86ad8) };
    return c[(size_t) jlimit (0, bs::kMaxBands - 1, b)];
}

//==============================================================================
Look::Look()
{
    setColour (ComboBox::backgroundColourId, Colour (0xff252932));
    setColour (ComboBox::textColourId, kText);
    setColour (ComboBox::outlineColourId, Colour (0xff343946));
    setColour (ComboBox::arrowColourId, kDim);
    setColour (PopupMenu::backgroundColourId, Colour (0xff20232b));
    setColour (PopupMenu::textColourId, kText);
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff343946));
    setColour (Label::textColourId, kText);
    setColour (Slider::textBoxTextColourId, kText);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Label::outlineColourId, Colours::transparentBlack);
    setColour (Label::outlineWhenEditingColourId, Colour (0xff343946));
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, Colour (0xff343946));
    setColour (TextButton::buttonColourId, Colour (0xff252932));
    setColour (TextButton::textColourOffId, kText);
    setColour (TextButton::textColourOnId, Colours::black);
    setColour (ToggleButton::textColourId, kText);
    setColour (ToggleButton::tickColourId, Colour (0xffff7a45));
    setColour (ToggleButton::tickDisabledColourId, kDim);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const bool bip = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const auto col = s.isEnabled() ? accent : kDim;

    Path track; track.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, a0, a1, true);
    g.setColour (Colour (0xff2b303a)); g.strokePath (track, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
    Path val; const float from = bip ? (a0 + a1) * 0.5f : a0;
    val.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, jmin (from, ang), jmax (from, ang), true);
    g.setColour (col); g.strokePath (val, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = rad - 9;
    g.setGradientFill (ColourGradient (Colour (0xff3a404c), c.x, c.y - kr, Colour (0xff22262e), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (Colour (0xff11131a)); g.drawEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2, 1.0f);
    Path p; p.addRoundedRectangle (-1.5f, -kr + 3, 3.0f, kr * 0.55f, 1.5f);
    g.setColour (s.isEnabled() ? Colours::white.withAlpha (0.9f) : kDim);
    g.fillPath (p, AffineTransform::rotation (ang).translated (c.x, c.y));
}

void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    const auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 4);
    g.setColour (box.findColour (ComboBox::outlineColourId)); g.drawRoundedRectangle (r, 4, 1);
    Path a; const float ax = (float) w - 14, ay = (float) h * 0.5f;
    a.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (kDim); g.fillPath (a);
}

void Look::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto base = b.getToggleState() ? b.findColour (TextButton::buttonOnColourId) : b.findColour (TextButton::buttonColourId);
    if (over) base = base.brighter (0.1f);
    if (down) base = base.darker (0.1f);
    g.setColour (base); g.fillRoundedRectangle (r, 4);
    g.setColour (Colour (0xff343946)); g.drawRoundedRectangle (r, 4, 1);
}

//==============================================================================
Knob::Knob (const String& name, bool bipolar)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 16);
    slider.getProperties().set ("bipolar", bipolar);
    slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    slider.setColour (Slider::textBoxTextColourId, kText);
    label.setText (name, dontSendNotification);
    label.setJustificationType (Justification::centred);
    label.setFont (FontOptions (11.0f, Font::bold));
    label.setColour (Label::textColourId, kDim);
    addAndMakeVisible (slider); addAndMakeVisible (label);
}
void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (14));
    slider.setBounds (r);
}

//==============================================================================
SpectrumView::SpectrumView (BandShaperProcessor& p) : proc (p)
{
    fftBuf.assign ((size_t) fftSize * 2, 0.0f);
}

void SpectrumView::resized()
{
    plot = getLocalBounds().toFloat().reduced (1.0f);
    anaPreDb.assign ((size_t) getWidth() + 1, -120.0f);
    anaPostDb.assign ((size_t) getWidth() + 1, -120.0f);
}

float SpectrumView::xOf (double f) const { return plot.getX() + plot.getWidth() * (float) (std::log (f / fMin) / std::log (fMax / fMin)); }
double SpectrumView::fOf (float x) const { return fMin * std::pow (fMax / fMin, (double) ((x - plot.getX()) / plot.getWidth())); }
float SpectrumView::yOfDb (double db) const { return plot.getCentreY() - (float) (db / dbScale) * (plot.getHeight() * 0.5f - 14.0f); }
double SpectrumView::dbOfY (float y) const { return (plot.getCentreY() - y) / (plot.getHeight() * 0.5f - 14.0f) * dbScale; }
float SpectrumView::yOfAna (float db) const { return plot.getBottom() - plot.getHeight() * jlimit (0.0f, 1.0f, (db + 90.0f) / 96.0f); }

float SpectrumView::getParam (int b, const char* id) const { return proc.apvts.getRawParameterValue (PID::band (b, id))->load(); }
void SpectrumView::setParam (int b, const char* id, float v)
{
    if (auto* p = proc.apvts.getParameter (PID::band (b, id))) p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void SpectrumView::updateAnalyser()
{
    auto grab = [this] (const std::vector<float>& src, std::vector<float>& dst)
    {
        const int w = proc.anaWrite.load (std::memory_order_acquire);
        for (int i = 0; i < fftSize; ++i)
            fftBuf[(size_t) i] = src[(size_t) ((w - fftSize + i) & (BandShaperProcessor::anaSize - 1))];
        std::fill (fftBuf.begin() + fftSize, fftBuf.end(), 0.0f);
        window.multiplyWithWindowingTable (fftBuf.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftBuf.data());
        const double rate = proc.getRate();
        const int W = getWidth();
        for (int x = 0; x < W; ++x)
        {
            const double f0 = fOf ((float) x), f1 = fOf ((float) x + 1);
            int b0 = (int) (f0 * fftSize / rate), b1 = (int) (f1 * fftSize / rate);
            b0 = jlimit (1, fftSize / 2 - 1, b0); b1 = jlimit (b0, fftSize / 2 - 1, b1);
            float m = 0; for (int b = b0; b <= b1; ++b) m = jmax (m, fftBuf[(size_t) b]);
            float db = Decibels::gainToDecibels (m * 4.0f / fftSize, -120.0f);
            db += 3.0f * (float) std::log2 (jmax (f0, 20.0) / 1000.0);        // +3 dB/oct tilt (musical balance)
            auto& v = dst[(size_t) x];
            v = db > v ? db : jmax (db, v - 1.6f);
        }
    };
    if ((int) anaPreDb.size() < getWidth()) return;
    grab (proc.anaPre, anaPreDb);
    grab (proc.anaPost, anaPostDb);
}

int SpectrumView::hitBand (Point<float> p) const
{
    int best = -1; float bd = 13.0f;
    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        if (getParam (b, "on") < 0.5f) continue;
        const Point<float> c (xOf (getParam (b, "freq")), yOfDb (getParam (b, "gain")));
        const float d = c.getDistanceFrom (p);
        if (d < bd) { bd = d; best = b; }
    }
    return best;
}

void SpectrumView::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff181b22), 0, 0, Colour (0xff101216), 0, (float) getHeight(), false));
    g.fillRoundedRectangle (plot, 6.0f);

    // grid
    g.setFont (FontOptions (10.5f));
    for (double f : { 20.0, 30.0, 40.0, 50.0, 60.0, 70.0, 80.0, 90.0, 100.0, 200.0, 300.0, 400.0, 500.0, 600.0, 700.0, 800.0, 900.0, 1000.0,
                      2000.0, 3000.0, 4000.0, 5000.0, 6000.0, 7000.0, 8000.0, 9000.0, 10000.0, 20000.0 })
    {
        const float x = xOf (f);
        const bool major = f == 20 || f == 50 || f == 100 || f == 200 || f == 500 || f == 1000 || f == 2000 || f == 5000 || f == 10000 || f == 20000;
        g.setColour (major ? kGrid : kGrid.withAlpha (0.45f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        if (major && f > 20 && f < 20000)
        {
            g.setColour (kDim);
            g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "k" : String ((int) f), (int) x + 3, (int) plot.getBottom() - 16, 30, 14, Justification::left);
        }
    }
    for (int d = -18; d <= 18; d += 6)
    {
        const float y = yOfDb (d);
        g.setColour (d == 0 ? kGrid.brighter (0.25f) : kGrid);
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (kDim);
        g.drawText ((d > 0 ? "+" : "") + String (d), (int) plot.getRight() - 34, (int) y - 7, 30, 14, Justification::right);
    }

    // analyser
    const int W = getWidth();
    if ((int) anaPostDb.size() >= W)
    {
        Path pre, post;
        pre.startNewSubPath (plot.getX(), plot.getBottom()); post.startNewSubPath (plot.getX(), plot.getBottom());
        for (int x = 0; x < W; x += 2)
        {
            pre.lineTo ((float) x, yOfAna (anaPreDb[(size_t) x]));
            post.lineTo ((float) x, yOfAna (anaPostDb[(size_t) x]));
        }
        pre.lineTo (plot.getRight(), plot.getBottom()); pre.closeSubPath();
        post.lineTo (plot.getRight(), plot.getBottom()); post.closeSubPath();
        g.setColour (Colour (0xff5d6575).withAlpha (0.22f)); g.fillPath (pre);
        g.setColour (Colour (0xff3f8fd8).withAlpha (0.18f)); g.fillPath (post);
        g.setColour (Colour (0xff6fb6ff).withAlpha (0.45f)); g.strokePath (post, PathStrokeType (1.0f));
    }

    // band curves
    const int ph = (int) proc.apvts.getRawParameterValue (PID::phase)->load();
    const double rate = proc.getRate();
    std::vector<std::complex<double>> total ((size_t) W, std::complex<double> (1.0, 0.0));
    bool any = false;
    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        const auto p = proc.bandParams (b);
        if (! p.on) continue;
        any = true;
        const float gr = proc.getMeterGr (b);
        const auto col = bandColour (b);
        Path dyn, stat;
        const float y0 = yOfDb (0);
        dyn.startNewSubPath (0, y0);
        for (int x = 0; x < W; x += 2)
        {
            const double f = fOf ((float) x);
            const auto hd = bs::bandResponse (ph, p.shape, p.freq, p.width, rate, f, p.gain + gr);
            const auto hs = bs::bandResponse (ph, p.shape, p.freq, p.width, rate, f, p.gain);
            for (int k = x; k < jmin (W, x + 2); ++k) total[(size_t) k] += hd - 1.0;
            const float yd = yOfDb (jlimit (-40.0, 40.0, 20 * std::log10 (std::abs (hd) + 1e-9)));
            const float ys = yOfDb (jlimit (-40.0, 40.0, 20 * std::log10 (std::abs (hs) + 1e-9)));
            dyn.lineTo ((float) x, yd);
            if (x == 0) stat.startNewSubPath ((float) x, ys); else stat.lineTo ((float) x, ys);
        }
        dyn.lineTo ((float) W, y0); dyn.closeSubPath();
        const bool sel = b == selected;
        g.setColour (col.withAlpha (sel ? 0.32f : 0.18f)); g.fillPath (dyn);
        g.setColour (col.withAlpha (sel ? 0.9f : 0.5f));
        g.strokePath (stat, PathStrokeType (sel ? 1.6f : 1.0f));
    }
    if (any)
    {
        Path t;
        for (int x = 0; x < W; x += 2)
        {
            const float y = yOfDb (jlimit (-40.0, 40.0, 20 * std::log10 (std::abs (total[(size_t) x]) + 1e-9)));
            if (x == 0) t.startNewSubPath ((float) x, y); else t.lineTo ((float) x, y);
        }
        g.setColour (Colours::white.withAlpha (0.85f)); g.strokePath (t, PathStrokeType (1.8f));
    }
    else
    {
        g.setColour (kDim); g.setFont (FontOptions (15.0f));
        g.drawText ("Double-click anywhere to create a band", plot.toNearestInt(), Justification::centred);
    }

    // band handles
    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        const auto p = proc.bandParams (b);
        if (! p.on) continue;
        const Point<float> c (xOf (p.freq), yOfDb (p.gain));
        const auto col = bandColour (b);
        if (b == selected || b == hover) { g.setColour (col.withAlpha (0.3f)); g.fillEllipse (c.x - 13, c.y - 13, 26, 26); }
        g.setColour (col); g.fillEllipse (c.x - 8, c.y - 8, 16, 16);
        g.setColour (Colours::black.withAlpha (0.85f)); g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (String (b + 1), Rectangle<float> (c.x - 8, c.y - 8, 16, 16), Justification::centred);
        if (p.solo) { g.setColour (Colours::white); g.drawText ("S", Rectangle<float> (c.x + 9, c.y - 18, 12, 12), Justification::centred); }
        if (b == selected || b == hover)
        {
            String info = String (p.freq >= 1000 ? String (p.freq / 1000.0f, 2) + " kHz" : String ((int) p.freq) + " Hz");
            if (std::abs (p.gain) > 0.05f) info << "  " << (p.gain > 0 ? "+" : "") << String (p.gain, 1) << " dB";
            const float gr = proc.getMeterGr (b);
            if (std::abs (gr) > 0.05f) info << "  (" << (gr > 0 ? "+" : "") << String (gr, 1) << ")";
            g.setColour (kText); g.setFont (FontOptions (12.0f));
            g.drawText (info, Rectangle<float> (c.x - 80, c.y + 13, 160, 16), Justification::centred);
        }
    }

    if (hoverX >= 0 && hover < 0)
    {
        const double f = fOf (hoverX);
        g.setColour (kDim); g.setFont (FontOptions (11.0f));
        g.drawText (f >= 1000 ? String (f / 1000.0, 2) + " kHz" : String ((int) f) + " Hz", (int) hoverX + 6, (int) plot.getY() + 6, 70, 14, Justification::left);
    }
}

void SpectrumView::mouseMove (const MouseEvent& e)
{
    hover = hitBand (e.position); hoverX = e.position.x;
    setMouseCursor (hover >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::CrosshairCursor);
    repaint();
}

void SpectrumView::mouseDown (const MouseEvent& e)
{
    const int b = hitBand (e.position);
    if (b < 0) return;
    selected = b; if (onSelect) onSelect (b);
    if (e.mods.isPopupMenu())
    {
        PopupMenu m;
        const int shapeNow = (int) getParam (b, "shape");
        m.addItem (1, "Bell", true, shapeNow == 0); m.addItem (2, "Low band (shelf)", true, shapeNow == 1); m.addItem (3, "High band (shelf)", true, shapeNow == 2);
        m.addSeparator();
        m.addItem (4, "Solo", true, getParam (b, "solo") > 0.5f);
        m.addItem (5, "Reset gain to 0 dB");
        m.addSeparator();
        m.addItem (6, "Delete band");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [this, b] (int r)
        {
            if (r >= 1 && r <= 3) setParam (b, "shape", (float) (r - 1));
            if (r == 4) setParam (b, "solo", getParam (b, "solo") > 0.5f ? 0.0f : 1.0f);
            if (r == 5) setParam (b, "gain", 0.0f);
            if (r == 6) { setParam (b, "on", 0.0f); setParam (b, "solo", 0.0f); }
            repaint();
        });
        return;
    }
    dragging = b; dragStart = e.position;
    dragF0 = getParam (b, "freq"); dragG0 = getParam (b, "gain");
    proc.undo.beginNewTransaction ("Move band");
    for (auto id : { "freq", "gain" }) if (auto* p = proc.apvts.getParameter (PID::band (b, id))) p->beginChangeGesture();
}

void SpectrumView::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const float dx = (e.position.x - dragStart.x) * fine, dy = (e.position.y - dragStart.y) * fine;
    const double f = jlimit (20.0, 20000.0, fOf (xOf (dragF0) + dx));
    double gdb = jlimit (-30.0, 30.0, dbOfY (yOfDb (dragG0) + dy));
    if (e.mods.isAltDown()) gdb = dragG0;   // alt: frequency only
    setParam (dragging, "freq", (float) f);
    setParam (dragging, "gain", (float) gdb);
    repaint();
}

void SpectrumView::mouseUp (const MouseEvent&)
{
    if (dragging >= 0)
        for (auto id : { "freq", "gain" }) if (auto* p = proc.apvts.getParameter (PID::band (dragging, id))) p->endChangeGesture();
    dragging = -1;
}

int SpectrumView::createBand (float f, float gdb)
{
    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        if (getParam (b, "on") > 0.5f) continue;
        proc.undo.beginNewTransaction ("Add band");
        for (auto* prm : proc.getParameters())
            if (auto* p = dynamic_cast<RangedAudioParameter*> (prm))
                if (p->getParameterID().startsWith ("b" + String (b + 1) + "_")) p->setValueNotifyingHost (p->getDefaultValue());
        setParam (b, "shape", f < 50.0f ? 1.0f : (f > 14000.0f ? 2.0f : 0.0f));
        setParam (b, "freq", f); setParam (b, "scfreq", f);
        setParam (b, "gain", gdb);
        setParam (b, "on", 1.0f);
        return b;
    }
    return -1;
}

void SpectrumView::mouseDoubleClick (const MouseEvent& e)
{
    const int hit = hitBand (e.position);
    if (hit >= 0)
    {
        proc.undo.beginNewTransaction ("Delete band");
        setParam (hit, "on", 0.0f); setParam (hit, "solo", 0.0f);
        if (selected == hit) { selected = -1; if (onSelect) onSelect (-1); }
    }
    else
    {
        const double gdb = std::abs (dbOfY (e.position.y)) < 1.5 ? 0.0 : jlimit (-30.0, 30.0, dbOfY (e.position.y));
        const int b = createBand ((float) fOf (e.position.x), (float) gdb);
        if (b >= 0) { selected = b; if (onSelect) onSelect (b); }
    }
    repaint();
}

void SpectrumView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    int b = hitBand (e.position);
    if (b < 0) b = selected;
    if (b < 0) return;
    const float wd = getParam (b, "width") * std::pow (2.0f, -w.deltaY * 1.5f);
    setParam (b, "width", jlimit (0.1f, 6.0f, wd));
    repaint();
}
} // namespace ui

//==============================================================================
BandShaperEditor::BandShaperEditor (BandShaperProcessor& p) : AudioProcessorEditor (p), proc (p), spectrum (p)
{
    setLookAndFeel (&look);

    addAndMakeVisible (spectrum);
    spectrum.onSelect = [this] (int b) { select (b); };

    presets.setTextWhenNothingSelected ("Presets");
    int id = 1;
    for (auto& fp : factoryPresets()) presets.addItem (fp.name, id++);
    presets.onChange = [this]
    {
        const int i = presets.getSelectedItemIndex();
        if (i < 0) return;
        proc.applyPreset (factoryPresets()[(size_t) i]);
        int first = -1;
        for (int b = 0; b < bs::kMaxBands && first < 0; ++b) if (proc.bandParams (b).on) first = b;
        select (first);
    };
    addAndMakeVisible (presets);

    phase.addItemList ({ "Dynamic Phase (zero latency)", "Linear Phase" }, 1);
    addAndMakeVisible (phase);
    phaseA = std::make_unique<CA> (proc.apvts, PID::phase, phase);

    for (auto* b : { &abA, &abB })
    {
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonOnColourId, Colour (0xffff7a45));
        addAndMakeVisible (*b);
    }
    abA.setToggleState (true, dontSendNotification);
    abA.onClick = [this] { proc.recallAB (0); abA.setToggleState (true, dontSendNotification); abB.setToggleState (false, dontSendNotification); select (selected); };
    abB.onClick = [this] { proc.recallAB (1); abB.setToggleState (true, dontSendNotification); abA.setToggleState (false, dontSendNotification); select (selected); };
    abA.setTooltip ("A/B compare: switch between two settings");
    undoBtn.onClick = [this] { proc.undo.undo(); };
    redoBtn.onClick = [this] { proc.undo.redo(); };
    addAndMakeVisible (undoBtn); addAndMakeVisible (redoBtn);

    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        tabs[(size_t) b] = std::make_unique<TextButton> ("BAND " + String (b + 1));
        auto& t = *tabs[(size_t) b];
        t.setColour (TextButton::buttonOnColourId, ui::bandColour (b));
        t.onClick = [this, b]
        {
            if (! proc.bandParams (b).on)
                if (auto* prm = proc.apvts.getParameter (PID::band (b, "on"))) prm->setValueNotifyingHost (1.0f);
            select (b);
        };
        addAndMakeVisible (t);
    }

    for (auto* k : { &thresh, &ratio, &range, &knee, &attack, &release, &freq, &width, &gain, &link, &scFreq, &scWidth, &lookahead, &mix, &output })
        addAndMakeVisible (*k);

    auto setupCombo = [this] (ComboBox& c, Label& l, const String& name, const StringArray& items)
    {
        c.addItemList (items, 1); addAndMakeVisible (c);
        l.setText (name, dontSendNotification); l.setFont (FontOptions (11.0f, Font::bold));
        l.setColour (Label::textColourId, kDim); addAndMakeVisible (l);
    };
    setupCombo (shape, shapeL, "SHAPE", { "Bell", "Low", "High" });
    setupCombo (mode, modeL, "MODE", { "Compress", "Expand" });
    setupCombo (dir, dirL, "DIRECTION", { "Downward", "Upward" });
    setupCombo (stereo, stereoL, "STEREO", { "Stereo", "Mid", "Side", "Left", "Right" });
    setupCombo (sc, scL, "SIDECHAIN", { "Internal", "External" });
    for (auto* t : { &scFree, &solo, &onBtn }) addAndMakeVisible (*t);

    hint.setText ("Double-click the display to create a band, or click a BAND button.", dontSendNotification);
    hint.setColour (Label::textColourId, kDim); hint.setJustificationType (Justification::centred);
    addChildComponent (hint);
    scWarn.setColour (Label::textColourId, Colour (0xffffc23d)); scWarn.setFont (FontOptions (11.5f));
    scWarn.setText ("No sidechain routed: open the sidechain section in Ableton's device title bar and pick a source track.", dontSendNotification);
    addChildComponent (scWarn);

    globalSA.push_back (std::make_unique<SA> (proc.apvts, PID::lookahead, lookahead.slider));
    globalSA.push_back (std::make_unique<SA> (proc.apvts, PID::mix, mix.slider));
    globalSA.push_back (std::make_unique<SA> (proc.apvts, PID::output, output.slider));

    int first = -1;
    for (int b = 0; b < bs::kMaxBands && first < 0; ++b) if (proc.bandParams (b).on) first = b;
    setSize (1200, 750);
    select (first);
    startTimerHz (30);
}

BandShaperEditor::~BandShaperEditor() { setLookAndFeel (nullptr); }

void BandShaperEditor::select (int b)
{
    selected = b;
    spectrum.selected = b;
    bindBand();
    repaint();
}

void BandShaperEditor::bindBand()
{
    bandSA.clear(); bandCA.clear(); bandBA.clear();
    const bool has = selected >= 0;
    for (Component* c : std::initializer_list<Component*> { &thresh, &ratio, &range, &knee, &attack, &release, &freq, &width, &gain, &link, &scFreq, &scWidth,
                                                            &shape, &mode, &dir, &stereo, &sc, &scFree, &solo, &onBtn,
                                                            &shapeL, &modeL, &dirL, &stereoL, &scL })
        c->setVisible (has);
    hint.setVisible (! has);
    for (int i = 0; i < bs::kMaxBands; ++i) tabs[(size_t) i]->setToggleState (i == selected, dontSendNotification);
    if (! has) return;

    look.accent = ui::bandColour (selected);
    auto bid = [this] (const char* id) { return PID::band (selected, id); };
    const std::pair<ui::Knob*, const char*> knobs[] { { &thresh, "thresh" }, { &ratio, "ratio" }, { &range, "range" }, { &knee, "knee" },
                                                      { &attack, "attack" }, { &release, "release" }, { &freq, "freq" }, { &width, "width" },
                                                      { &gain, "gain" }, { &link, "link" }, { &scFreq, "scfreq" }, { &scWidth, "scwidth" } };
    for (auto& [k, id] : knobs) bandSA.push_back (std::make_unique<SA> (proc.apvts, bid (id), k->slider));
    const std::pair<ComboBox*, const char*> combos[] { { &shape, "shape" }, { &mode, "mode" }, { &dir, "dir" }, { &stereo, "stereo" }, { &sc, "sc" } };
    for (auto& [c, id] : combos) bandCA.push_back (std::make_unique<CA> (proc.apvts, bid (id), *c));
    const std::pair<Button*, const char*> btns[] { { &scFree, "scfree" }, { &solo, "solo" }, { &onBtn, "on" } };
    for (auto& [bt, id] : btns) bandBA.push_back (std::make_unique<BA> (proc.apvts, bid (id), *bt));
    for (auto* t : { &scFree, &solo, &onBtn }) t->setColour (ToggleButton::tickColourId, ui::bandColour (selected));
}

void BandShaperEditor::timerCallback()
{
    if (! ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
    undoBtn.setEnabled (proc.undo.canUndo()); redoBtn.setEnabled (proc.undo.canRedo());

    spectrum.updateAnalyser();
    spectrum.repaint();
    for (int b = 0; b < bs::kMaxBands; ++b)
    {
        const bool on = proc.bandParams (b).on;
        if (on != lastOn[(size_t) b])
        {
            lastOn[(size_t) b] = on;
            tabs[(size_t) b]->setColour (TextButton::textColourOffId, on ? ui::bandColour (b) : kDim);
        }
    }
    if (selected >= 0)
    {
        const auto p = proc.bandParams (selected);
        width.setEnabled (p.shape == bs::Bell);
        link.setEnabled (p.stereo == bs::Both);
        scFreq.setEnabled (p.scFree); scWidth.setEnabled (p.scFree && p.shape == bs::Bell);
        scWarn.setVisible (p.extSidechain && ! proc.hasSidechainSignal());
    }
    else scWarn.setVisible (false);
    repaint (meterArea);
}

void BandShaperEditor::paintMeter (Graphics& g, Rectangle<int> area)
{
    g.setColour (kDim); g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("LEVEL / GAIN", area.removeFromTop (14), Justification::centred);
    if (selected < 0) return;
    const auto p = proc.bandParams (selected);
    auto r = area.reduced (4, 4).toFloat();
    auto lvlR = r.removeFromLeft (r.getWidth() * 0.5f - 3); r.removeFromLeft (6);
    auto grR = r;
    auto yL = [&lvlR] (float db) { return lvlR.getBottom() - lvlR.getHeight() * jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    g.setColour (Colour (0xff101216)); g.fillRoundedRectangle (lvlR, 3); g.fillRoundedRectangle (grR, 3);
    const float lv = proc.getMeterLevel (selected);
    g.setColour (ui::bandColour (selected).withAlpha (0.8f));
    g.fillRect (Rectangle<float> (lvlR.getX() + 2, yL (lv), lvlR.getWidth() - 4, lvlR.getBottom() - yL (lv)));
    g.setColour (Colours::white); g.fillRect (lvlR.getX(), yL (p.threshold) - 1, lvlR.getWidth(), 2.0f);
    const float gr = proc.getMeterGr (selected), rng = jmax (1.0f, p.range);
    const float cy = grR.getCentreY(), half = grR.getHeight() * 0.5f;
    const float gy = cy - jlimit (-1.0f, 1.0f, gr / rng) * half;
    g.setColour (gr < 0 ? Colour (0xffff5a4a) : Colour (0xff6fdc6f));
    g.fillRect (Rectangle<float> (grR.getX() + 2, jmin (cy, gy), grR.getWidth() - 4, std::abs (gy - cy)));
    g.setColour (kGrid.brighter (0.3f)); g.drawHorizontalLine ((int) cy, grR.getX(), grR.getRight());
    g.setColour (kText); g.setFont (FontOptions (10.5f));
    g.drawText (String (gr, 1), grR.toNearestInt().withHeight (14).translated (0, (int) grR.getHeight() + 2), Justification::centred);
    g.drawText (lv < -59 ? "-inf" : String (lv, 0), lvlR.toNearestInt().withHeight (14).translated (0, (int) lvlR.getHeight() + 2), Justification::centred);
}

void BandShaperEditor::paint (Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (Colours::white); g.setFont (FontOptions (21.0f, Font::bold));
    g.drawText ("BAND SHAPER", 18, 10, 200, 28, Justification::left);
    g.setColour (kDim); g.setFont (FontOptions (11.5f));
    g.drawText (String::fromUTF8 ("multiband compressor / expander  \xc2\xb7  dgussmann"), 172, 16, 300, 18, Justification::left);

    g.setColour (kPanel);
    g.fillRoundedRectangle (panelArea.toFloat(), 8);
    g.fillRoundedRectangle (globalArea.toFloat(), 8);
    if (selected >= 0)
    {
        g.setColour (ui::bandColour (selected));
        g.fillRoundedRectangle (panelArea.toFloat().removeFromTop (3).reduced (8, 0), 1.5f);
    }
    g.setColour (kDim); g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("GLOBAL", globalArea.withHeight (24), Justification::centred);
    paintMeter (g, meterArea);
}

void BandShaperEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (48).reduced (12, 10);
    redoBtn.setBounds (top.removeFromRight (56)); top.removeFromRight (6);
    undoBtn.setBounds (top.removeFromRight (56)); top.removeFromRight (16);
    abB.setBounds (top.removeFromRight (30)); top.removeFromRight (4);
    abA.setBounds (top.removeFromRight (30)); top.removeFromRight (16);
    phase.setBounds (top.removeFromRight (210)); top.removeFromRight (10);
    presets.setBounds (top.removeFromRight (240));

    spectrum.setBounds (r.removeFromTop (400).reduced (12, 0));
    auto tabRow = r.removeFromTop (40).reduced (12, 7);
    const int tw = (tabRow.getWidth() - 5 * 6) / 6;
    for (int b = 0; b < bs::kMaxBands; ++b) { tabs[(size_t) b]->setBounds (tabRow.removeFromLeft (tw)); tabRow.removeFromLeft (6); }

    auto bottom = r.reduced (12, 4);
    globalArea = bottom.removeFromRight (230);
    bottom.removeFromRight (10);
    panelArea = bottom;

    auto p = panelArea.reduced (12, 10);
    p.removeFromTop (2);
    hint.setBounds (panelArea);
    meterArea = p.removeFromRight (70);
    p.removeFromRight (10);
    auto combos = p.removeFromRight (300);
    const int kw = 80, kh = 100;
    auto row1 = p.removeFromTop (kh), row2 = p.removeFromTop (kh + 4).withTrimmedTop (4);
    for (auto* k : { &thresh, &ratio, &range, &knee, &attack, &release }) k->setBounds (row1.removeFromLeft (kw));
    for (auto* k : { &freq, &width, &gain, &link, &scFreq, &scWidth }) k->setBounds (row2.removeFromLeft (kw));

    auto cell = [&combos] (int col, int row) { return Rectangle<int> (combos.getX() + col * 150, combos.getY() + row * 48, 140, 44); };
    auto place = [] (ComboBox& c, Label& l, Rectangle<int> a) { l.setBounds (a.removeFromTop (16)); c.setBounds (a.removeFromTop (24)); };
    place (shape, shapeL, cell (0, 0)); place (stereo, stereoL, cell (1, 0));
    place (mode, modeL, cell (0, 1));   place (dir, dirL, cell (1, 1));
    place (sc, scL, cell (0, 2));
    scFree.setBounds (cell (1, 2).withTrimmedTop (16).withHeight (24));
    onBtn.setBounds (cell (0, 3).withTrimmedTop (12).withHeight (24));
    solo.setBounds (cell (1, 3).withTrimmedTop (12).withHeight (24));
    scWarn.setBounds (panelArea.getX() + 12, panelArea.getBottom() - 20, panelArea.getWidth() - 24, 16);

    auto g = globalArea.reduced (10, 26);
    phase.setTooltip ("Dynamic Phase: zero latency. Linear Phase: no phase shift at all, adds latency.");
    auto gk = g.removeFromTop (kh);
    lookahead.setBounds (gk.removeFromLeft (kw)); gk.removeFromLeft (25);
    mix.setBounds (gk.removeFromLeft (kw));
    g.removeFromTop (8);
    output.setBounds (g.removeFromTop (kh).withSizeKeepingCentre (kw, kh));
}
