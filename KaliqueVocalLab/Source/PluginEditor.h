#pragma once

#include "PluginProcessor.h"
#include "UI/ClassicView.h"
#include "UI/LiquidView.h"
#include "UI/Theme.h"

#include <memory>

namespace KVL
{
/**
    The window, and nothing else.

    It owns the theme, the one tooltip window, and whichever of the two
    interfaces is showing. Minimal Liquid is the default; Classic Mode is
    the 0.5.0 interface, kept whole. Swapping between them is a matter of
    destroying one child and building the other, which is cheap and avoids
    two views both holding parameter attachments and both running timers.

    The three preferences - theme, motion, which interface - live in the
    processor's state tree, so they save with the project and come back with
    it, and they stay out of the host's parameter list where a theme choice
    has no business being.
*/
class KaliqueVocalLabEditor final : public juce::AudioProcessorEditor
{
public:
    explicit KaliqueVocalLabEditor (KaliqueVocalLabProcessor&);
    ~KaliqueVocalLabEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /**
        Pulls everything the display shows from the processor.

        Public and separate from the timers so an offline renderer can drive
        it directly: the screenshot mode in Tests/Verify.cpp has no message
        loop running and would otherwise capture a window that had never
        been updated.
    */
    void refreshDisplays();

    /** Null in Classic Mode. Used by the offline harness and the renderer. */
    LiquidView* getLiquidView() noexcept { return liquidView.get(); }

    /** Null unless Classic Mode is showing. */
    ClassicView* getClassicView() noexcept { return classicView.get(); }

    /** Used by the screenshot mode to exercise both interfaces. */
    void setClassicMode (bool useClassic);
    void setDarkMode (bool useDark);
    void setReduceMotion (bool);
    void setDetailsOpen (bool);

private:
    int getMinimumHeight();
    int getMaximumHeight();
    void showSettingsMenu();
    void applyTheme();
    void buildView();

    KaliqueVocalLabProcessor& processor;

    Theme theme = Theme::lightMinimalLiquid();
    juce::TooltipWindow tooltips { this, 600 };

    std::unique_ptr<LiquidView> liquidView;
    std::unique_ptr<ClassicView> classicView;

    bool classicMode = false;
    bool darkMode = false;
    bool reduceMotion = false;

    int heightWithoutDrawer = 640;
    int drawerExtra = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaliqueVocalLabEditor)
};
} // namespace KVL
