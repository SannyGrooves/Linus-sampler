#include "ui/MasterEqPanel.h"

namespace linus::ui
{
using fx::geq::BandParams;
using fx::geq::Shape;

namespace
{
juce::String hzText (double hz)
{
    return hz >= 1000.0 ? juce::String (hz / 1000.0, hz >= 10000.0 ? 1 : 2) + " kHz" : juce::String (hz, hz < 100.0 ? 1 : 0) + " Hz";
}
juce::String dbText (double db) { return (db > 0.05 ? "+" : "") + juce::String (db, 1) + " dB"; }
} // namespace

// ------------------------------------------------------------------------------------------------
// Response curve with band handles
// ------------------------------------------------------------------------------------------------

struct MasterEqDialog::CurveView final : public juce::Component, public juce::SettableTooltipClient
{
    static constexpr double fMin = 20.0, fMax = 20000.0, dbRange = 24.0;

    explicit CurveView (MasterEqDialog& o) : owner (o)
    {
        setTooltip ("Drag a numbered handle to set frequency and gain, use the mouse wheel for Q, double-click to switch a band on or off.");
    }

    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (1.0f).withTrimmedLeft (34.0f).withTrimmedBottom (18.0f).withTrimmedRight (8.0f).withTrimmedTop (8.0f); }
    float xOf (double hz) const
    {
        const auto p = plot();
        return p.getX() + (float) (std::log (juce::jlimit (fMin, fMax, hz) / fMin) / std::log (fMax / fMin)) * p.getWidth();
    }
    double hzOf (float x) const
    {
        const auto p = plot();
        return fMin * std::pow (fMax / fMin, (double) juce::jlimit (0.0f, 1.0f, (x - p.getX()) / p.getWidth()));
    }
    float yOf (double db) const
    {
        const auto p = plot();
        return p.getCentreY() - (float) (juce::jlimit (-dbRange - 2.0, dbRange + 2.0, db) / dbRange) * p.getHeight() * 0.5f;
    }
    double dbOf (float y) const
    {
        const auto p = plot();
        return (p.getCentreY() - y) / (p.getHeight() * 0.5f) * dbRange;
    }
    juce::Point<float> handleOf (int band) const
    {
        const auto p = owner.eq.getBand (band);
        return { xOf (p.freqHz), yOf (fx::geq::shapeUsesGain (p.shape) ? p.gainDb : 0.0) };
    }
    int hitHandle (juce::Point<float> pos) const
    {
        int best = -1;
        float bestD = 14.0f;
        for (int b = 0; b < MasterEq::kNumBands; ++b)
            if (const float d = handleOf (b).getDistanceFrom (pos); d < bestD) { bestD = d; best = b; }
        return best;
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (colours::well);
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);

        const auto p = plot();
        g.setFont (Fonts::body (10.0f));
        for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            const float x = xOf (f);
            g.setColour (colours::line.withAlpha (0.5f));
            g.drawVerticalLine (juce::roundToInt (x), p.getY(), p.getBottom());
            g.setColour (colours::faint);
            g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f), juce::Rectangle<float> (x - 20.0f, p.getBottom() + 2.0f, 40.0f, 14.0f), juce::Justification::centred);
        }
        for (int db = -24; db <= 24; db += 6)
        {
            const float y = yOf (db);
            g.setColour (db == 0 ? colours::dim.withAlpha (0.6f) : colours::line.withAlpha (0.5f));
            g.drawHorizontalLine (juce::roundToInt (y), p.getX(), p.getRight());
            g.setColour (colours::faint);
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (bounds.getX() + 2.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
        }

        const auto c = owner.eq.curve (owner.ctx.sampler().getEngine().getSampleRate());
        const int n = juce::jmax (2, (int) p.getWidth() / 2);
        auto freqAt = [&] (int i) { return fMin * std::pow (fMax / fMin, (double) i / (double) (n - 1)); };

        g.saveState();
        g.reduceClipRegion (p.toNearestInt());

        // selected band
        const int sel = owner.selectedBand;
        if (c.used[(size_t) sel])
        {
            juce::Path band;
            band.startNewSubPath (p.getX(), yOf (0.0));
            for (int i = 0; i < n; ++i) band.lineTo (xOf (freqAt (i)), yOf (c.bandDb (sel, freqAt (i))));
            band.lineTo (p.getRight(), yOf (0.0));
            band.closeSubPath();
            g.setColour (colours::teal.withAlpha (0.16f));
            g.fillPath (band);
        }

        // total response
        juce::Path total;
        for (int i = 0; i < n; ++i)
        {
            const auto pt = juce::Point<float> (xOf (freqAt (i)), yOf (c.totalDb (freqAt (i))));
            if (i == 0) total.startNewSubPath (pt); else total.lineTo (pt);
        }
        g.setColour (c.on ? colours::amber : colours::faint);
        g.strokePath (total, juce::PathStrokeType (2.0f));
        g.restoreState();

        // handles
        for (int b = 0; b < MasterEq::kNumBands; ++b)
        {
            const auto bp = owner.eq.getBand (b);
            const auto h = handleOf (b);
            auto r = juce::Rectangle<float> (18.0f, 18.0f).withCentre (h);
            g.setColour (b == sel ? colours::amber : (bp.enabled ? colours::unitHi : colours::well));
            g.fillEllipse (r);
            g.setColour (bp.enabled ? colours::amber : colours::faint);
            g.drawEllipse (r, 1.2f);
            g.setColour (b == sel ? juce::Colour (0xff241a06) : (bp.enabled ? colours::text : colours::faint));
            g.setFont (Fonts::semibold (11.0f));
            g.drawText (juce::String (b + 1), r, juce::Justification::centred);
        }

        if (! c.on)
        {
            g.setColour (colours::dim);
            g.setFont (Fonts::semibold (12.0f));
            g.drawText ("EQ OUT (bypassed)", p.reduced (8.0f).toNearestInt(), juce::Justification::topRight);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragBand = hitHandle (e.position);
        if (dragBand >= 0) owner.selectBand (dragBand);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragBand < 0) return;
        auto p = owner.eq.getBand (dragBand);
        p.enabled = true;
        p.freqHz = hzOf (e.position.x);
        if (fx::geq::shapeUsesGain (p.shape)) p.gainDb = juce::jlimit (-dbRange, dbRange, dbOf (e.position.y));
        owner.setBand (dragBand, p);
    }
    void mouseUp (const juce::MouseEvent&) override { dragBand = -1; }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int b = hitHandle (e.position);
        if (b < 0) return;
        auto p = owner.eq.getBand (b);
        p.enabled = ! p.enabled;
        owner.setBand (b, p);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        auto p = owner.eq.getBand (owner.selectedBand);
        p.q = juce::jlimit (fx::geq::range::kQMin, fx::geq::range::kQMax, p.q * std::pow (2.0, (double) w.deltaY * 2.0));
        owner.setBand (owner.selectedBand, p);
    }

    MasterEqDialog& owner;
    int dragBand = -1;
};

// ------------------------------------------------------------------------------------------------
// One band: on/off, shape, frequency, gain, Q, slope
// ------------------------------------------------------------------------------------------------

struct MasterEqDialog::BandStrip final : public juce::Component
{
    BandStrip (MasterEqDialog& o, int b) : owner (o), band (b)
    {
        makeToggle (enable, colours::teal);
        enable.setButtonText (juce::String (b + 1));
        enable.setTooltip ("Band on / off");
        enable.onClick = [this] { edit ([this] (BandParams& p) { p.enabled = enable.getToggleState(); }); };
        addAndMakeVisible (enable);

        for (int s = 0; s < (int) Shape::Count; ++s) shape.box.addItem (fx::geq::shapeName ((Shape) s), s + 1);
        shape.box.onChange = [this]
        {
            edit ([this] (BandParams& p)
            {
                const auto s = (Shape) (shape.box.getSelectedId() - 1);
                if (s == p.shape) return;
                p.shape = s;
                p.enabled = true;
                p.q = s == Shape::Bell ? 1.0 : fx::geq::range::kButterworthQ;
                p.slopeDbOct = (s == Shape::LowShelf || s == Shape::HighShelf || s == Shape::TiltShelf) ? 6.0 : 12.0;
            });
        };
        addAndMakeVisible (shape);

        setup (freq, 10.0, 30000.0, 1000.0, [] (double v) { return hzText (v); }, [] (BandParams& p, double v) { p.freqHz = v; });
        setup (gain, -30.0, 30.0, 0.0, [] (double v) { return dbText (v); }, [] (BandParams& p, double v) { p.gainDb = v; });
        setup (q, 0.1, 40.0, 1.0, [] (double v) { return juce::String (v, 2); }, [] (BandParams& p, double v) { p.q = v; });
        setup (slope, 0.0, 96.0, 24.0, [] (double v) { return juce::String (v, 1) + " dB/oct"; }, [] (BandParams& p, double v) { p.slopeDbOct = v; });
        gain.knob.setDoubleClickReturnValue (true, 0.0);
    }

    template <typename Fmt, typename Apply>
    void setup (LabelledKnob& k, double lo, double hi, double mid, Fmt fmt, Apply apply)
    {
        k.knob.setRange (lo, hi, 0.0);
        if (mid > lo && mid < hi && lo >= 0.0) k.knob.setSkewFactorFromMidPoint (mid);
        k.knob.setPopupDisplayEnabled (true, true, nullptr);
        k.knob.textFromValueFunction = fmt;
        k.knob.onValueChange = [this, &k, apply] { const double v = k.knob.getValue(); edit ([&] (BandParams& p) { apply (p, v); }); };
        addAndMakeVisible (k);
    }

    template <typename Fn>
    void edit (Fn change)
    {
        auto p = owner.eq.getBand (band);
        change (p);
        owner.selectedBand = band;
        owner.setBand (band, p);
    }

    void refresh (const BandParams& p, bool isSelected)
    {
        selected = isSelected;
        enable.setToggleState (p.enabled, juce::dontSendNotification);
        shape.box.setSelectedId ((int) p.shape + 1, juce::dontSendNotification);
        const std::array<std::pair<LabelledKnob*, double>, 4> values { { { &freq, p.freqHz }, { &gain, p.gainDb }, { &q, p.q }, { &slope, p.slopeDbOct } } };
        for (const auto& [k, v] : values)
            if (! k->knob.isMouseButtonDown()) k->knob.setValue (v, juce::dontSendNotification);
        gain.setEnabled (fx::geq::shapeUsesGain (p.shape));
        slope.setEnabled (fx::geq::shapeUsesSlope (p.shape));
        gain.setAlpha (gain.isEnabled() ? 1.0f : 0.35f);
        slope.setAlpha (slope.isEnabled() ? 1.0f : 0.35f);
        valueLine = hzText (p.freqHz) + (fx::geq::shapeUsesGain (p.shape) ? "  " + dbText (p.gainDb) : juce::String());
        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override { owner.selectBand (band); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::unit);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (selected ? colours::amber : juce::Colours::black);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, selected ? 1.5f : 1.0f);
        g.setColour (colours::text);
        g.setFont (Fonts::semibold (12.5f));
        g.drawText (MasterEq::defaultBandName (band), 42, 4, getWidth() - 48, 16, juce::Justification::left);
        g.setColour (colours::dim);
        g.setFont (Fonts::body (10.5f));
        g.drawText (valueLine, 42, 19, getWidth() - 48, 12, juce::Justification::left);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        enable.setBounds (r.getX(), r.getY() + 2, 28, 24);
        r.removeFromTop (30);
        shape.setBounds (r.removeFromTop (38));
        r.removeFromTop (4);
        const int w = r.getWidth() / 2, h = juce::jmin (64, r.getHeight() / 2);
        freq.setBounds (r.getX(), r.getY(), w, h);
        gain.setBounds (r.getX() + w, r.getY(), w, h);
        q.setBounds (r.getX(), r.getY() + h, w, h);
        slope.setBounds (r.getX() + w, r.getY() + h, w, h);
    }

    MasterEqDialog& owner;
    int band;
    bool selected = false;
    juce::String valueLine;
    juce::TextButton enable;
    ChoiceControl shape { "Shape" };
    LabelledKnob freq { "Freq" }, gain { "Gain" }, q { "Q" }, slope { "Slope" };
};

// ------------------------------------------------------------------------------------------------
// Dialog
// ------------------------------------------------------------------------------------------------

MasterEqDialog::MasterEqDialog (UiContext& c)
    : Overlay ("Master EQ  -  main output", 1040, 640), ctx (c), eq (c.sampler().getEngine().masterEq)
{
    curve = std::make_unique<CurveView> (*this);
    addAndMakeVisible (*curve);
    for (int b = 0; b < MasterEq::kNumBands; ++b) addAndMakeVisible (strips.add (new BandStrip (*this, b)));

    makeToggle (onButton, colours::teal);
    onButton.setTooltip ("Switch the master EQ in or out (A/B against the flat signal)");
    onButton.onClick = [this] { eq.on.store (onButton.getToggleState()); refreshControls(); };
    flatButton.setTooltip ("Reset every band to its default and the output trim to 0 dB");
    flatButton.onClick = [this] { eq.resetToDefaults(); refreshControls(); ctx.setStatus ("Master EQ reset to flat"); };
    trim.knob.setRange (-24.0, 24.0, 0.1);
    trim.knob.setDoubleClickReturnValue (true, 0.0);
    trim.knob.setPopupDisplayEnabled (true, true, nullptr);
    trim.knob.textFromValueFunction = [] (double v) { return dbText (v); };
    trim.knob.onValueChange = [this] { eq.outputGainDb.store ((float) trim.knob.getValue()); curve->repaint(); };
    for (auto* comp : std::initializer_list<juce::Component*> { &onButton, &flatButton, &trim }) addAndMakeVisible (comp);

    refreshControls();
    startTimerHz (15);
}

MasterEqDialog::~MasterEqDialog() { stopTimer(); }

MasterEqDialog::Snapshot MasterEqDialog::snapshot() const
{
    Snapshot s;
    for (int b = 0; b < MasterEq::kNumBands; ++b) s.bands[(size_t) b] = eq.getBand (b);
    s.on = eq.on.load();
    s.trim = eq.outputGainDb.load();
    return s;
}

void MasterEqDialog::timerCallback()
{
    if (! (snapshot() == shown)) refreshControls();
}

void MasterEqDialog::refreshControls()
{
    shown = snapshot();
    for (int b = 0; b < strips.size(); ++b) strips[b]->refresh (shown.bands[(size_t) b], b == selectedBand);
    onButton.setToggleState (shown.on, juce::dontSendNotification);
    onButton.setButtonText (shown.on ? "EQ in" : "EQ out");
    if (! trim.knob.isMouseButtonDown()) trim.knob.setValue (shown.trim, juce::dontSendNotification);
    curve->repaint();
}

void MasterEqDialog::setBand (int band, const BandParams& p)
{
    eq.setBand (band, p);
    refreshControls();
}

void MasterEqDialog::selectBand (int band)
{
    selectedBand = juce::jlimit (0, MasterEq::kNumBands - 1, band);
    refreshControls();
}

void MasterEqDialog::paint (juce::Graphics& g)
{
    Overlay::paint (g);
    g.setColour (colours::faint);
    g.setFont (Fonts::body (11.0f));
    g.drawFittedText ("General EQ on the main output, before the master volume. Analog-matched minimum-phase filters "
                      "(GeneralEQ-24B design), so the curve is exactly what you hear.",
                      sideArea.withTop (flatButton.getBottom() + 14), juce::Justification::topLeft, 12);
}

void MasterEqDialog::layout (juce::Rectangle<int> r)
{
    sideArea = r.removeFromRight (130);
    r.removeFromRight (14);
    auto side = sideArea;
    onButton.setBounds (side.removeFromTop (30));
    side.removeFromTop (12);
    trim.setBounds (side.removeFromTop (76).withSizeKeepingCentre (70, 76));
    side.removeFromTop (8);
    flatButton.setBounds (side.removeFromTop (28));

    auto stripsArea = r.removeFromBottom (juce::jmin (210, r.getHeight() / 2));
    r.removeFromBottom (12);
    curve->setBounds (r);
    const int gap = 8, n = strips.size();
    const int w = (stripsArea.getWidth() - (n - 1) * gap) / n;
    for (auto* s : strips) { s->setBounds (stripsArea.removeFromLeft (w)); stripsArea.removeFromLeft (gap); }
}

} // namespace linus::ui
