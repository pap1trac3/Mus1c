#include "PresetBubbles.h"
#include "../PluginProcessor.h"

namespace KVL
{
namespace
{
    constexpr float restingDiameter = 72.0f;
    constexpr float selectedDiameter = 92.0f;
    constexpr float gap = 14.0f;

    /** First letters of the artist, or of the preset when there is none. */
    juce::String initialsOf (const Preset& preset)
    {
        const auto source = preset.inspiredBy.isNotEmpty() ? preset.inspiredBy : preset.name;
        juce::String result;

        for (const auto& word : juce::StringArray::fromTokens (source, " ", {}))
            if (word.isNotEmpty() && result.length() < 2)
                result << word[0];

        return result.toUpperCase();
    }
}

juce::Colour PresetBubbles::colourForPreset (const juce::String& id)
{
    // Derived from the id, so a preset keeps its colour for ever without
    // anyone having to choose 36 of them by hand, and adding a preset to
    // the JSON does not shuffle everyone else's.
    const auto hash = (juce::uint32) id.hashCode();
    const auto hue = (float) (hash % 1000u) / 1000.0f;

    return juce::Colour::fromHSV (hue, 0.62f, 0.92f, 1.0f);
}

// ---------------------------------------------------------------------------
PresetBubbles::PresetBubbles (KaliqueVocalLabProcessor& p, const Theme& t)
    : processor (p), theme (&t)
{
    rebuild();
}

void PresetBubbles::rebuild()
{
    const auto selectedId = processor.getCurrentPresetId();
    const auto favourites = juce::StringArray::fromTokens (
        processor.getUiProperty ("favourites", "").toString(), ",", {});

    bubbles.clear();

    juce::Random random { 0x6cb1e5 };

    const auto matches = [this] (const Preset& preset)
    {
        return filter.isEmpty()
               || preset.name.containsIgnoreCase (filter)
               || preset.inspiredBy.containsIgnoreCase (filter)
               || preset.description.containsIgnoreCase (filter);
    };

    for (const auto& preset : PresetLibrary::getAllPresets())
    {
        if (! matches (preset))
            continue;

        Bubble bubble;
        bubble.id = preset.id;
        bubble.name = preset.name;
        bubble.artist = preset.inspiredBy;
        bubble.initials = initialsOf (preset);
        bubble.selected = preset.id == selectedId;
        bubble.driftPhase = random.nextFloat() * juce::MathConstants<float>::twoPi;
        bubble.driftRate = 0.35f + random.nextFloat() * 0.4f;

        bubbles.push_back (std::move (bubble));
    }

    // The loaded preset first, then favourites, then the file's own order.
    // Sorting the loaded one to the front means it is always reachable
    // without scrolling, which matters once a filter has been cleared.
    std::stable_sort (bubbles.begin(), bubbles.end(),
        [&favourites] (const Bubble& a, const Bubble& b)
        {
            const auto rank = [&favourites] (const Bubble& bubble)
            {
                if (bubble.selected)
                    return 0;

                return favourites.contains (bubble.id) ? 1 : 2;
            };

            return rank (a) < rank (b);
        });

    layOut();
}

void PresetBubbles::layOut()
{
    auto x = gap + selectedDiameter * 0.5f;

    for (auto& bubble : bubbles)
    {
        const auto diameter = bubble.selected ? selectedDiameter : restingDiameter;
        bubble.x = x;
        x += diameter * 0.5f + gap + restingDiameter * 0.5f;
    }

    contentWidth = x;
    scrollOffset = juce::jlimit (juce::jmin (0.0f, (float) getWidth() - contentWidth), 0.0f,
                                 scrollOffset);
}

void PresetBubbles::resized()
{
    layOut();
}

void PresetBubbles::setFilter (const juce::String& text)
{
    if (text == filter)
        return;

    filter = text;
    scrollOffset = 0.0f;
    rebuild();
    repaint();
}

void PresetBubbles::refreshSelection()
{
    rebuild();
    repaint();
}

void PresetBubbles::advance (float secondsElapsed, bool reduceMotion)
{
    motionEnabled = ! reduceMotion;

    if (! motionEnabled)
        return;

    time += secondsElapsed;

    for (auto& bubble : bubbles)
        bubble.driftPhase += secondsElapsed * bubble.driftRate;

    repaint();
}

float PresetBubbles::radiusOf (const Bubble& bubble) const
{
    return (bubble.selected ? selectedDiameter : restingDiameter) * 0.5f;
}

juce::Point<float> PresetBubbles::centreOf (const Bubble& bubble) const
{
    const auto baseline = (float) getHeight() * 0.44f;

    // The selected bubble floats higher, and everything bobs a little. The
    // bob is vertical only: drifting sideways would make the strip's own
    // scrolling hard to follow.
    const auto lift = bubble.selected ? -8.0f : 0.0f;
    const auto bob = motionEnabled ? 3.0f * std::sin (bubble.driftPhase) : 0.0f;

    return { bubble.x + scrollOffset, baseline + lift + bob };
}

int PresetBubbles::bubbleAt (juce::Point<float> position) const
{
    // Backwards, so the bubble drawn on top is the one picked up.
    for (int i = (int) bubbles.size() - 1; i >= 0; --i)
        if (centreOf (bubbles[(size_t) i]).getDistanceFrom (position)
            <= radiusOf (bubbles[(size_t) i]))
            return i;

    return -1;
}

// ---------------------------------------------------------------------------
void PresetBubbles::paint (juce::Graphics& g)
{
    const auto favourites = juce::StringArray::fromTokens (
        processor.getUiProperty ("favourites", "").toString(), ",", {});

    for (int i = 0; i < (int) bubbles.size(); ++i)
    {
        const auto& bubble = bubbles[(size_t) i];
        const auto isDragged = i == dragged;

        auto centre = centreOf (bubble);
        auto radius = radiusOf (bubble);

        if (isDragged)
        {
            centre = dragPosition;
            radius *= 1.06f;
        }

        if (centre.x + radius < -20.0f || centre.x - radius > (float) getWidth() + 20.0f)
            continue;

        const auto circle = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f)
                                .withCentre (centre);
        const auto tint = colourForPreset (bubble.id);

        // --- shadow ---------------------------------------------------------
        g.setColour (theme->cardShadow);
        g.fillEllipse (circle.translated (0.0f, 3.0f).reduced (1.0f));

        // --- body -----------------------------------------------------------
        {
            // The selected bubble is chrome; the rest are pale glass with a
            // hint of their own colour, so one bubble reads as current
            // without the other 35 competing.
            const auto top = bubble.selected ? theme->orbHighlight
                                             : theme->card.interpolatedWith (tint, 0.10f);
            const auto bottom = bubble.selected ? theme->orbViolet
                                                : theme->card.interpolatedWith (tint, 0.26f);

            juce::ColourGradient body (top, circle.getCentreX(), circle.getY(),
                                       bottom, circle.getCentreX(), circle.getBottom(), false);

            if (bubble.selected)
                body.addColour (0.5, theme->orbCyan);

            g.setGradientFill (body);
            g.fillEllipse (circle);
        }

        // On a dark ground a strong specular reads as a grey blob stuck to
        // the bubble rather than as a highlight on it.
        const auto sheen = theme->isDark ? (bubble.selected ? 0.30f : 0.10f)
                                         : (bubble.selected ? 0.55f : 0.35f);
        g.setColour (juce::Colours::white.withAlpha (sheen));
        g.fillEllipse (juce::Rectangle<float> (radius * 1.0f, radius * 0.6f)
                           .withCentre ({ centre.x - radius * 0.22f, centre.y - radius * 0.44f }));

        // --- edge -----------------------------------------------------------
        if (bubble.selected)
        {
            g.setColour (theme->accent.withAlpha (0.75f));
            g.drawEllipse (circle.reduced (1.0f), 2.5f);
        }
        else
        {
            g.setColour (i == hovered ? tint.withAlpha (0.85f) : theme->cardBorder);
            g.drawEllipse (circle.reduced (0.5f), i == hovered ? 2.0f : 1.0f);
        }

        if (favourites.contains (bubble.id))
        {
            g.setColour (theme->accent);
            g.fillEllipse (centre.x + radius * 0.52f, centre.y - radius * 0.72f, 6.0f, 6.0f);
        }

        // --- initials and name ----------------------------------------------
        g.setColour (theme->isDark && ! bubble.selected ? theme->text
                                                        : juce::Colour (0xff15151c));
        g.setFont (Fonts::display (radius * 0.62f));
        g.drawText (bubble.initials, circle, juce::Justification::centred, false);

        g.setColour (bubble.selected ? theme->text : theme->textMuted);
        g.setFont (Fonts::body (10.5f, bubble.selected));
        g.drawText (bubble.name,
                    juce::Rectangle<float> (centre.x - radius - 10.0f,
                                            centre.y + radius + 4.0f,
                                            radius * 2.0f + 20.0f, 13.0f),
                    juce::Justification::centred, false);
    }

    // The edge fades, so a bubble scrolling out does not simply get cut.
    const auto fade = 26.0f;
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill ({ theme->background, bounds.getX(), 0.0f,
                         theme->background.withAlpha (0.0f), bounds.getX() + fade, 0.0f, false });
    g.fillRect (bounds.withWidth (fade));

    g.setGradientFill ({ theme->background, bounds.getRight(), 0.0f,
                         theme->background.withAlpha (0.0f), bounds.getRight() - fade, 0.0f, false });
    g.fillRect (bounds.withLeft (bounds.getRight() - fade));
}

// ---------------------------------------------------------------------------
void PresetBubbles::mouseMove (const juce::MouseEvent& event)
{
    const auto index = bubbleAt (event.position);

    if (index != hovered)
    {
        hovered = index;
        setMouseCursor (index >= 0 ? juce::MouseCursor::PointingHandCursor
                                   : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void PresetBubbles::mouseExit (const juce::MouseEvent&)
{
    if (hovered >= 0)
    {
        hovered = -1;
        repaint();
    }
}

void PresetBubbles::mouseDown (const juce::MouseEvent& event)
{
    dragged = bubbleAt (event.position);
    draggingStrip = dragged < 0;
    dragStartScroll = scrollOffset;
    dragPosition = event.position;
    lastMorphAmount = 0.0f;

    if (dragged >= 0 && event.mods.isPopupMenu())
    {
        // Right-click toggles a favourite. Favourites sort to the front, so
        // the handful of presets someone actually uses stop being buried
        // among the other thirty.
        const auto id = bubbles[(size_t) dragged].id;
        auto favourites = juce::StringArray::fromTokens (
            processor.getUiProperty ("favourites", "").toString(), ",", {});

        if (favourites.contains (id))
            favourites.removeString (id);
        else
            favourites.add (id);

        processor.setUiProperty ("favourites", favourites.joinIntoString (","));
        dragged = -1;
        rebuild();
        repaint();
    }
}

void PresetBubbles::mouseDrag (const juce::MouseEvent& event)
{
    if (draggingStrip)
    {
        scrollOffset = juce::jlimit (juce::jmin (0.0f, (float) getWidth() - contentWidth), 0.0f,
                                     dragStartScroll + (float) event.getDistanceFromDragStartX());
        repaint();
        return;
    }

    if (dragged < 0)
        return;

    dragPosition = event.position;

    if (! getOrbCentre || ! getOrbRadius || ! onMorph)
    {
        repaint();
        return;
    }

    // How deep into the orb the bubble is dragged is how much of it gets
    // blended in: touching the edge is a hint of the preset, dead centre is
    // all of it. The blend is applied live, so the gesture is something you
    // hear rather than something you commit to blind.
    const auto orbCentre = getOrbCentre();
    const auto orbRadius = juce::jmax (1.0f, getOrbRadius());
    const auto distance = dragPosition.getDistanceFrom (orbCentre);
    const auto amount = juce::jlimit (0.0f, 1.0f, 1.0f - distance / orbRadius);

    if (std::abs (amount - lastMorphAmount) > 0.004f)
    {
        lastMorphAmount = amount;
        onMorph (bubbles[(size_t) dragged].id, amount);

        if (onMorphPreview)
            onMorphPreview (bubbles[(size_t) dragged].id, amount,
                            colourForPreset (bubbles[(size_t) dragged].id));
    }

    repaint();
}

void PresetBubbles::mouseUp (const juce::MouseEvent& event)
{
    if (draggingStrip || dragged < 0)
    {
        draggingStrip = false;
        dragged = -1;
        return;
    }

    const auto id = bubbles[(size_t) dragged].id;
    const auto wasDrag = event.getDistanceFromDragStart() > 4;

    dragged = -1;

    if (onMorphPreview)
        onMorphPreview (id, 0.0f, juce::Colours::transparentBlack);

    if (! wasDrag)
    {
        if (onLoad)
            onLoad (id);
    }
    else if (lastMorphAmount >= 0.999f && onLoad)
    {
        // Dropped dead centre: that is a load, not a blend, and saying so
        // means the preset name in the header matches what is playing.
        onLoad (id);
    }

    lastMorphAmount = 0.0f;
    rebuild();
    repaint();
}
} // namespace KVL
