#pragma once

#include "../PluginProcessor.h"
#include "Controls.h"
#include "EQCurve.h"
#include "LookAndFeel.h"
#include "Meters.h"

#include <array>

namespace KVL
{
/**
    Classic Mode: the 0.5.0 interface, kept as it was.

    Three tabs rather than one wall of knobs: Kalique's own description of the
    workflow was "find the preset, then fix three things", so Main holds the
    eight controls that get touched on every vocal and the rest are one click
    away instead of competing for the same attention.

    Minimal Liquid replaced this as the default in 0.7, but it is kept whole
    rather than deleted: it is denser, every control is visible at once, and
    some sessions want that. The Settings menu switches between them.

    Everything the display shows is pulled by one 30 Hz timer. Nothing on the
    audio thread calls into the UI.
*/
class ClassicView final : public juce::Component,
                          private juce::Timer,
                          private juce::KeyListener
{
public:
    explicit ClassicView (KaliqueVocalLabProcessor&);
    ~ClassicView() override;

    /** 0 Main, 1 Space, 2 Dynamics, 3 FX. For the offline renderer. */
    void setTab (int index) { tabs.setCurrentTabIndex (juce::jlimit (0, 3, index)); }

    void paint (juce::Graphics&) override;
    void resized() override;

    /**
        Pulls everything the display shows from the processor.

        Public and separate from the timer so an offline renderer can drive
        it directly: the screenshot mode in Tests/Verify.cpp has no message
        loop running and would otherwise capture a window that had never
        been updated.
    */
    void refreshDisplays();

private:
    void timerCallback() override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;

    void rebuildPresetMenu();
    void presetMenuChanged();
    void stepPreset (int delta);
    void saveUserPreset();
    void toggleAB();
    void copyToOtherSlot();

    KaliqueVocalLabProcessor& processor;
    KaliqueLookAndFeel lookAndFeel;

    // --- Top bar ------------------------------------------------------------
    juce::Label title { {}, "KALIQUE VOCAL LAB" };
    juce::ComboBox presetMenu;
    juce::TextEditor presetSearch;
    juce::TextButton abButton { "A" };
    juce::TextButton copyButton { "A>B" };
    juce::TextButton saveButton { "Save" };
    juce::ToggleButton bypassButton { "Bypass" };
    juce::ToggleButton lowLatencyButton { "Low Lat" };

    // --- Tabs ---------------------------------------------------------------
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    juce::Component mainTab, spaceTab, dynamicsTab, fxTab;

    std::vector<std::unique_ptr<ParameterKnob>> mainKnobs, spaceKnobs, dynamicsKnobs, fxKnobs;

    /** The three list controls on the FX tab, with their captions. */
    std::array<std::unique_ptr<juce::ComboBox>, 3> fxMenus;
    std::array<std::unique_ptr<juce::Label>, 3> fxMenuLabels;
    std::array<std::unique_ptr<juce::Label>, 3> fxRowCaptions;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 3>
        fxMenuAttachments;

    SectionPanel pitchPanel { "Pitch" };
    PitchReadout pitchReadout;
    juce::ComboBox keyMenu, scaleMenu;
    juce::Label keyLabel { {}, "Key" }, scaleLabel { {}, "Scale" };
    std::unique_ptr<ParameterKnob> tuneAmountKnob, retuneSpeedKnob, formantKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttachment,
                                                                            scaleAttachment,
                                                                            reverbTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment,
                                                                          autoGainAttachment,
                                                                          lowLatencyAttachment;

    juce::ComboBox reverbTypeMenu;
    juce::Label reverbTypeLabel { {}, "Type" };
    juce::ToggleButton autoGainButton { "Auto Gain" };

    SectionPanel metersPanel { {} };
    LevelMeter inputMeter { "IN", LevelMeter::Direction::Upwards };
    LevelMeter gainReductionMeter { "GR", LevelMeter::Direction::Downwards };
    LevelMeter outputMeter { "OUT", LevelMeter::Direction::Upwards };

    SectionPanel eqPanel { "EQ" };
    EQCurve eqCurve;

    /**
        The four Dynamic amounts, laid out under the curve.

        Evenly spaced rather than sitting under their bands: Low is at
        200 Hz and Low Mid at 350 Hz, which on a log axis are nine per cent
        of the width apart, so frequency-aligned sliders would overlap.
    */
    std::array<std::unique_ptr<juce::Slider>, 4> dynSliders;
    std::array<std::unique_ptr<juce::Label>, 4> dynLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 4>
        dynAttachments;
    juce::Label dynHeading { {}, "DYNAMIC" };

    juce::Label footer { {}, "Artist-inspired. Not affiliated with or endorsed by the artists." };
    juce::Label presetDescription;

    /**
        A/B. Two complete parameter snapshots, swapped by the button.

        Stored as ValueTrees rather than as 32 floats so a later version can
        add a parameter without silently dropping it from the comparison.
    */
    juce::ValueTree slotA, slotB;
    bool usingSlotA = true;

    juce::StringArray presetIdsInMenu;
    double lastTimerSeconds = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClassicView)
};
} // namespace KVL
