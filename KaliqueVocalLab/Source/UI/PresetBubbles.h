#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

#include <functional>
#include <vector>

namespace KVL
{
class KaliqueVocalLabProcessor;

/**
    The preset list, as bubbles that drift.

    One component for the whole strip rather than one per preset: there are
    36 of them, they overlap while drifting, and the drag-to-morph gesture
    needs to hand a bubble to the orb. Drawing them directly keeps all of
    that in one place and means a drifting bubble costs a path fill rather
    than a child component's repaint.

    Gestures:
      - click a bubble        load that preset
      - drag a bubble onto the orb   morph: the deeper into the orb, the more
                              of the dragged preset is blended with the one
                              already loaded. Release commits what you hear.
      - drag the strip        scroll it sideways
*/
class PresetBubbles final : public juce::Component
{
public:
    PresetBubbles (KaliqueVocalLabProcessor&, const Theme&);

    /** Called from the editor's frame timer. */
    void advance (float secondsElapsed, bool reduceMotion);

    /** Narrows the strip to presets matching the text. Empty shows all. */
    void setFilter (const juce::String&);

    /** Re-reads which preset is loaded and re-sorts. */
    void refreshSelection();

    void setTheme (const Theme& t) { theme = &t; repaint(); }

    /** Where the orb is, in this component's coordinates, for the morph. */
    std::function<juce::Point<float>()> getOrbCentre;
    std::function<float()> getOrbRadius;

    /** Live blend while a bubble is over the orb, then committed on release. */
    std::function<void (const juce::String& presetId, float amount)> onMorph;
    std::function<void (const juce::String& presetId)> onLoad;
    std::function<void (const juce::String& presetId, float amount, juce::Colour)> onMorphPreview;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** A stable colour per preset, used for the orb flash and the bubble rim. */
    static juce::Colour colourForPreset (const juce::String& id);

private:
    struct Bubble
    {
        juce::String id, name, initials, artist;
        float x = 0.0f;              // resting centre, before drift
        float driftPhase = 0.0f, driftRate = 0.0f;
        bool selected = false;
    };

    void rebuild();
    void layOut();
    juce::Point<float> centreOf (const Bubble&) const;
    float radiusOf (const Bubble&) const;
    int bubbleAt (juce::Point<float>) const;

    KaliqueVocalLabProcessor& processor;
    const Theme* theme;

    std::vector<Bubble> bubbles;
    juce::String filter;

    float scrollOffset = 0.0f;
    float contentWidth = 0.0f;
    float time = 0.0f;
    bool motionEnabled = true;

    int hovered = -1;
    int dragged = -1;
    bool draggingStrip = false;
    float dragStartScroll = 0.0f;
    juce::Point<float> dragPosition;
    float lastMorphAmount = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBubbles)
};
} // namespace KVL
