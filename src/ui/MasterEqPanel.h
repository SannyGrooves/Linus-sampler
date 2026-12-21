#pragma once

#include "ui/Dialogs.h"

namespace linus::ui
{

/** Master section: General EQ on the main output (GeneralEQ-24B filter design and dynamic EQ).
    A response curve with draggable band handles on top, one strip per band below, the dynamics of the selected
    band under the strips, and EQ in/out, output trim and "Flat" on the right. Everything edits Engine::masterEq
    directly; a timer picks up changes made elsewhere (session load, New session) and drives the meters. */
class MasterEqDialog final : public Overlay, private juce::Timer
{
public:
    explicit MasterEqDialog (UiContext& c);
    ~MasterEqDialog() override;
    void paint (juce::Graphics&) override;

private:
    struct CurveView;
    struct BandStrip;
    struct DynamicsRow;
    struct Snapshot
    {
        std::array<fx::geq::BandParams, MasterEq::kNumBands> bands {};
        std::array<fx::geq::DynParams, MasterEq::kNumBands> dyns {};
        bool on = true;
        float trim = 0.0f;
        bool operator== (const Snapshot& o) const noexcept { return bands == o.bands && dyns == o.dyns && on == o.on && trim == o.trim; }
    };

    void layout (juce::Rectangle<int> content) override;
    void timerCallback() override;
    Snapshot snapshot() const;
    void refreshControls();
    void updateMeters();
    void setBand (int band, const fx::geq::BandParams& p);
    void setDynamics (int band, const fx::geq::DynParams& d);
    void selectBand (int band);

    UiContext& ctx;
    MasterEq& eq;
    std::unique_ptr<CurveView> curve;
    juce::OwnedArray<BandStrip> strips;
    std::unique_ptr<DynamicsRow> dynRow;
    juce::TextButton onButton { "EQ in" }, flatButton { "Flat" };
    LabelledKnob trim { "Output" };
    juce::Rectangle<int> sideArea;
    Snapshot shown;
    int selectedBand = 2;
    bool wasMoving = false;
};

} // namespace linus::ui
