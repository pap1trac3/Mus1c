#pragma once

#include "PluginProcessor.h"
#include "UI/Controls.h"
#include "UI/EQCurve.h"
#include "UI/LookAndFeel.h"
#include "UI/Meters.h"

namespace KVL
{
/**
    The editor.

    Three tabs rather than one wall of knobs: Kalique's own description of the
    workflow was "find the preset, then fix three things", so Main holds the
    eight controls that get touched on every vocal and the rest are one click
    away instead of competing for the same attention.

    Everything the display shows is pulled by one 30 Hz timer. Nothing on the
    audio thread calls into the UI.
*/
class KaliqueVocalLabEditor final : public juce::AudioProcessorEditor,
                                    private juce::Timer,
                                    private juce::KeyListener
{
public:
    explicit KaliqueVocalLabEditor (KaliqueVocalLabProcessor&);
    ~KaliqueVocalLabEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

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
    juce::TooltipWindow tooltips { this, 600 };

    // --- Top bar ------------------------------------------------------------
    juce::Label title { {}, "KALIQUE VOCAL LAB" };
    juce::ComboBox presetMenu;
    juce::TextEditor presetSearch;
    juce::TextButton abButton { "A" };
    juce::TextButton copyButton { "A>B" };
    juce::TextButton saveButton { "Save" };
    juce::ToggleButton bypassButton { "Bypass" };

    // --- Tabs ---------------------------------------------------------------
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    juce::Component mainTab, spaceTab, dynamicsTab;

    std::vector<std::unique_ptr<ParameterKnob>> mainKnobs, spaceKnobs, dynamicsKnobs;

    SectionPanel pitchPanel { "Pitch" };
    PitchReadout pitchReadout;
    juce::ComboBox keyMenu, scaleMenu;
    juce::Label keyLabel { {}, "Key" }, scaleLabel { {}, "Scale" };
    std::unique_ptr<ParameterKnob> tuneAmountKnob, retuneSpeedKnob, formantKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAttachment,
                                                                            scaleAttachment,
                                                                            reverbTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment,
                                                                          autoGainAttachment;

    juce::ComboBox reverbTypeMenu;
    juce::Label reverbTypeLabel { {}, "Type" };
    juce::ToggleButton autoGainButton { "Auto Gain" };

    SectionPanel metersPanel { {} };
    LevelMeter inputMeter { "IN", LevelMeter::Direction::Upwards };
    LevelMeter gainReductionMeter { "GR", LevelMeter::Direction::Downwards };
    LevelMeter outputMeter { "OUT", LevelMeter::Direction::Upwards };

    SectionPanel eqPanel { "EQ" };
    EQCurve eqCurve;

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaliqueVocalLabEditor)
};
} // namespace KVL
