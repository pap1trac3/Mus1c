#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "EQCurve.h"
#include "LiquidOrb.h"
#include "MinimalSlider.h"
#include "PresetBubbles.h"
#include "SmallOrb.h"
#include "Theme.h"

#include <array>
#include <memory>
#include <vector>

namespace KVL
{
class KaliqueVocalLabProcessor;

/**
    Minimal Liquid: the default interface.

    A near-white ground with slow pearl blobs drifting across it, the preset
    name set large, a strip of preset bubbles, and one chrome orb in the
    middle that is both the autotune control and the thing that tells you
    what note it heard. Four effect orbs ring it, sized by their values.
    Everything else - compressor, saturation, air, width, gate, exciter,
    parallel, limiter, and the EQ - lives in a drawer that is shut until
    you want it.

    The whole view runs off one 60 Hz timer. Nothing is allocated per frame:
    the orb's field image is sized on resize, and the blobs are gradients.
*/
class LiquidView final : public juce::Component,
                         private juce::Timer
{
public:
    LiquidView (KaliqueVocalLabProcessor&, const Theme&);
    ~LiquidView() override;

    void setTheme (const Theme&);
    void setReduceMotion (bool);

    /** Pulls everything the display shows; the frame timer calls it. */
    void refreshDisplays();

    /** Opens or closes the Details drawer. */
    void setDetailsOpen (bool shouldBeOpen);

    /** 0 is the Dynamics page, 1 is Chorus / Delay / Reverb. */
    void setDrawerPage (int page);
    bool isDetailsOpen() const { return detailsOpen; }

    /** The settings button's menu is built by the editor shell. */
    std::function<void()> onSettings;

    /**
        Asks the shell to make room for the drawer.

        The drawer cannot overlay: at 640 pixels the orb, the bubbles, the
        header and the voice bar already fill the window, so an overlay
        would hide the one control the whole design is built around. The
        window grows instead, and shrinks back when the drawer closes.
    */
    std::function<void (int extraHeight)> onDrawerHeightChanged;

    /** How much taller the window has to be with the drawer open. */
    static int drawerExtraHeight();

    /**
        The children a pointer lands on.

        Exposed so the offline harness can drive the same gestures a mouse
        would, on a machine with no window manager: without these the drag
        and tap behaviour would be the one part of the interface nothing
        ever checked.
    */
    LiquidOrb& getOrb() noexcept { return orb; }
    SmallOrb& getEffectOrb (int index) noexcept { return *effectOrbs[(size_t) index]; }
    PresetBubbles& getBubbles() noexcept { return bubbles; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void buildDetails();
    void buildEffects();
    void loadPreset (const juce::String& id);
    void layOutOrbs (juce::Rectangle<int> area);
    juce::String subtitleText() const;

    KaliqueVocalLabProcessor& processor;
    const Theme* theme;

    LiquidLookAndFeel look;
    juce::TextEditor search;
    juce::TextButton lowLatencyButton { "Low Latency" };
    juce::TextButton settingsButton { "Settings" };
    juce::TextButton detailsButton { "Details" };
    juce::TextButton talkButton { "Hold to talk" };

    LiquidOrb orb;
    PresetBubbles bubbles;
    std::array<std::unique_ptr<SmallOrb>, 4> effectOrbs;
    std::vector<std::unique_ptr<MinimalSlider>> detailSliders;

    /**
        The drawer's second page.

        Sixteen more controls would have doubled the drawer's height if they
        shared a page with the first eight. Two pages behind one toggle keeps
        the window the size it was.
    */
    std::vector<std::unique_ptr<MinimalSlider>> effectSliders;
    std::array<std::unique_ptr<juce::ComboBox>, 3> effectMenus;
    std::array<std::unique_ptr<juce::Label>, 3> effectMenuLabels;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>, 3>
        effectMenuAttachments;

    juce::TextButton dynamicsPageButton { "Dynamics" };
    juce::TextButton effectsPageButton { "Chorus / Delay / Reverb" };
    int drawerPage = 0;

    EQCurve eqCurve;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lowLatencyAttachment;

    void renderBackground();

    /** The drifting pearl blobs: position, size and drift rate. */
    struct Blob { float x, y, radius, phase, rate; };
    std::array<Blob, 4> blobs;

    /**
        The blobs, rasterised once every few frames instead of every frame.

        Four screen-sized radial gradients are the single most expensive
        thing in the window, and they drift slowly enough that redrawing
        them sixty times a second buys nothing a viewer can see. Cached at
        quarter resolution - a gradient has no detail to lose - and
        refreshed at about twelve frames a second.
    */
    juce::Image backgroundCache;
    float backgroundAge = 0.0f;
    bool backgroundDirty = true;

    bool detailsOpen = false;
    float detailsOpenAmount = 0.0f;     // eased, so the drawer slides
    bool reduceMotion = false;
    bool listening = false;

    float time = 0.0f;
    double lastFrameSeconds = 0.0;
    float micLevel = 0.0f;
    float rippleCountdown = 0.0f;

    juce::Rectangle<int> orbArea, drawerArea, voiceArea, headerArea, bubbleArea;
    juce::Rectangle<int> latencyReadout;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiquidView)
};
} // namespace KVL
