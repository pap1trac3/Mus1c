#include "LiquidOrb.h"
#include "../ParameterIDs.h"
#include "../PitchCorrector.h"
#include "../PluginProcessor.h"

namespace KVL
{
namespace
{
    constexpr float rippleSeconds = 0.9f;
    constexpr float flashSeconds = 0.5f;

    /** Hz to a MIDI note number, which is what noteName takes. */
    float midiNoteOf (float hz)
    {
        return hz > 1.0f ? 69.0f + 12.0f * std::log2 (hz / 440.0f) : 0.0f;
    }
}

LiquidOrb::LiquidOrb (KaliqueVocalLabProcessor& p, const Theme& t)
    : processor (p), theme (&t)
{
    juce::Random random { 0x51a7ed };

    // Irrational-ish rates so the blobs never fall into a repeating pattern:
    // a loop a viewer can spot is the thing that makes an animation read as
    // a loop rather than as a liquid.
    for (size_t i = 0; i < blobs.size(); ++i)
    {
        auto& blob = blobs[i];
        blob.angle = random.nextFloat() * juce::MathConstants<float>::twoPi;
        blob.angularRate = 0.17f + 0.11f * (float) i + random.nextFloat() * 0.08f;
        blob.orbit = 0.14f + 0.07f * (float) i;
        blob.radius = 0.40f - 0.035f * (float) i;
        blob.breathPhase = random.nextFloat() * juce::MathConstants<float>::twoPi;
        blob.breathRate = 0.31f + 0.19f * random.nextFloat();
    }

    setOpaque (false);
    setWantsKeyboardFocus (false);
}

LiquidOrb::~LiquidOrb() = default;

juce::RangedAudioParameter* LiquidOrb::amountParameter() const
{
    return processor.getParameters().getParameter (ParamID::autotuneAmt);
}

juce::RangedAudioParameter* LiquidOrb::speedParameter() const
{
    return processor.getParameters().getParameter (ParamID::autotuneSpeed);
}

// ---------------------------------------------------------------------------
void LiquidOrb::advance (float secondsElapsed, float inputLevelDb, bool reduceMotion)
{
    motionEnabled = ! reduceMotion;

    // Level to a 0-1 drive: -48 dB is still, -6 dB is as lively as it gets.
    const auto target = juce::jlimit (0.0f, 1.0f, (inputLevelDb + 48.0f) / 42.0f);
    const auto rate = target > energy ? 12.0f : 2.5f;
    energy += (target - energy) * juce::jlimit (0.0f, 1.0f, rate * secondsElapsed);

    if (motionEnabled)
    {
        // Flow speed rides the voice: still when nothing is playing, and
        // about three times as fast when a line is in full flight.
        const auto speed = 1.0f + energy * 2.2f;
        flowPhase += secondsElapsed * speed;

        for (auto& blob : blobs)
        {
            blob.angle += secondsElapsed * blob.angularRate * speed;
            blob.breathPhase += secondsElapsed * blob.breathRate * speed;
        }
    }

    const auto detected = processor.getPitchCorrector().getDetectedHz();

    if (processor.getPitchCorrector().isVoiced() && detected > 20.0f)
    {
        // Iridescence follows pitch within the octave, so the orb's colour
        // moves with the melody rather than with absolute frequency.
        const auto note = midiNoteOf (detected);
        const auto withinOctave = std::fmod (note, 12.0f) / 12.0f;
        hueShift += (withinOctave - hueShift) * juce::jlimit (0.0f, 1.0f, 3.0f * secondsElapsed);
    }

    if (rippleAge >= 0.0f)
    {
        rippleAge += secondsElapsed;

        if (rippleAge > rippleSeconds)
            rippleAge = -1.0f;
    }

    if (flashAge >= 0.0f)
    {
        flashAge += secondsElapsed;

        if (flashAge > flashSeconds)
            flashAge = -1.0f;
    }

    repaint();
}

void LiquidOrb::addRipple (float strength)
{
    rippleAge = 0.0f;
    rippleStrength = juce::jlimit (0.0f, 1.0f, strength);
}

void LiquidOrb::flash (juce::Colour colour)
{
    flashAge = 0.0f;
    flashColour = colour;
}

void LiquidOrb::setMorphPreview (float amount, juce::Colour colour)
{
    morphAmount = juce::jlimit (0.0f, 1.0f, amount);
    morphColour = colour;
    repaint();
}

bool LiquidOrb::containsPoint (juce::Point<float> localPoint) const
{
    const auto bounds = getLocalBounds().toFloat();
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;

    return localPoint.getDistanceFrom (bounds.getCentre()) <= radius;
}

// ---------------------------------------------------------------------------
/**
    Rasterises the metaball field into an ARGB image.

    Rendered at a fixed modest resolution and then drawn scaled up: the shape
    is all low frequencies, so the rescale costs nothing visible, and it
    keeps the per-frame work independent of how large the orb is on screen.
*/
void LiquidOrb::renderField (float fieldRadius)
{
    if (! field.isValid())
        return;

    const auto size = field.getWidth();
    juce::Image::BitmapData pixels (field, juce::Image::BitmapData::writeOnly);

    struct Centre { float x, y, r; };
    std::array<Centre, 5> centres {};

    for (size_t i = 0; i < blobs.size(); ++i)
    {
        const auto& blob = blobs[i];
        const auto breathe = 1.0f + 0.22f * std::sin (blob.breathPhase);
        const auto orbit = blob.orbit * (1.0f + 0.35f * energy);

        centres[i] = { 0.5f + orbit * std::cos (blob.angle),
                       0.5f + orbit * std::sin (blob.angle * 1.13f),
                       blob.radius * breathe * fieldRadius };
    }

    const auto highlight = theme->orbHighlight;
    const auto cyan = theme->orbCyan;
    const auto violet = theme->orbViolet;
    const auto shade = theme->orbShade;

    for (int y = 0; y < size; ++y)
    {
        auto* row = (juce::uint32*) pixels.getLinePointer (y);
        const auto v = (float) y / (float) (size - 1);

        for (int x = 0; x < size; ++x)
        {
            const auto u = (float) x / (float) (size - 1);

            auto sum = 0.0f;

            for (const auto& centre : centres)
            {
                const auto dx = u - centre.x;
                const auto dy = v - centre.y;
                const auto d2 = dx * dx + dy * dy + 1.0e-5f;

                // Inverse-square falloff: the classic metaball kernel, and
                // the reason two blobs merge into one surface instead of
                // overlapping as two circles.
                sum += centre.r * centre.r / d2;
            }

            // The surface is where the field crosses 1. A little smoothing
            // either side of it turns a jagged threshold into an edge.
            const auto alpha = juce::jlimit (0.0f, 1.0f, (sum - 0.85f) * 2.6f);

            if (alpha <= 0.004f)
            {
                row[x] = 0;
                continue;
            }

            // Shade by how deep into the field the pixel is and by how high
            // up the orb it sits, which is what gives the blob a rounded
            // metallic body rather than a flat silhouette. The white is kept
            // deliberately weak: lifting it to the top of its range washed
            // the whole thing out into one pale smear with no chrome left.
            const auto depth = juce::jlimit (0.0f, 1.0f, (sum - 1.0f) * 0.45f);
            const auto lift = juce::jlimit (0.0f, 1.0f, 0.5f + (0.45f - v) * 1.1f);

            auto colour = shade.interpolatedWith (violet, 0.30f + 0.55f * depth);
            colour = colour.interpolatedWith (cyan, 0.22f + 0.5f * hueShift);
            colour = colour.interpolatedWith (highlight, lift * 0.42f);

            row[x] = colour.withAlpha (alpha).getARGB();
        }
    }
}

// ---------------------------------------------------------------------------
void LiquidOrb::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto circle = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());
    const auto radius = diameter * 0.5f;

    // --- outer glow ---------------------------------------------------------
    {
        juce::ColourGradient glow (theme->accent.withAlpha (0.16f), circle.getCentreX(),
                                   circle.getCentreY(),
                                   theme->accent.withAlpha (0.0f), circle.getCentreX(),
                                   circle.getY() - radius * 0.35f, true);
        g.setGradientFill (glow);
        g.fillEllipse (circle.expanded (radius * 0.3f));
    }

    // --- chrome body --------------------------------------------------------
    {
        juce::ColourGradient chrome (theme->orbHighlight, circle.getCentreX(),
                                     circle.getY() + radius * 0.25f,
                                     theme->orbShade, circle.getCentreX(),
                                     circle.getBottom(), false);
        chrome.addColour (0.42, theme->orbCyan);
        chrome.addColour (0.72, theme->orbViolet);
        g.setGradientFill (chrome);
        g.fillEllipse (circle);
    }

    // --- liquid ------------------------------------------------------------
    if (motionEnabled && field.isValid())
    {
        renderField (0.52f);

        juce::Graphics::ScopedSaveState state (g);

        juce::Path clip;
        clip.addEllipse (circle.reduced (1.0f));
        g.reduceClipRegion (clip);

        g.setOpacity (0.62f);
        g.drawImage (field, circle, juce::RectanglePlacement::stretchToFit);
        g.setOpacity (1.0f);
    }

    // --- specular ----------------------------------------------------------
    {
        const auto spot = juce::Rectangle<float> (radius * 0.9f, radius * 0.55f)
                              .withCentre ({ circle.getCentreX() - radius * 0.22f,
                                             circle.getCentreY() - radius * 0.52f });

        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.72f), spot.getCentreX(),
                                    spot.getCentreY(),
                                    juce::Colours::white.withAlpha (0.0f), spot.getCentreX(),
                                    spot.getBottom(), true);
        g.setGradientFill (sheen);
        g.fillEllipse (spot);
    }

    // --- morph preview ------------------------------------------------------
    if (morphAmount > 0.001f)
    {
        g.setColour (morphColour.withAlpha (0.28f * morphAmount));
        g.fillEllipse (circle);

        g.setColour (morphColour);
        g.drawEllipse (circle.reduced (2.0f), 3.0f);
    }

    // --- preset flash -------------------------------------------------------
    if (flashAge >= 0.0f)
    {
        const auto fade = 1.0f - flashAge / flashSeconds;
        g.setColour (flashColour.withAlpha (0.35f * fade * fade));
        g.fillEllipse (circle);
    }

    // --- voice ripple -------------------------------------------------------
    if (rippleAge >= 0.0f)
    {
        const auto progress = rippleAge / rippleSeconds;
        const auto fade = (1.0f - progress) * rippleStrength;

        for (int ring = 0; ring < 3; ++ring)
        {
            const auto offset = progress + (float) ring * 0.22f;

            if (offset > 1.0f)
                continue;

            const auto ringRadius = radius * (0.2f + 0.95f * offset);

            g.setColour (theme->accent.withAlpha (0.42f * fade * (1.0f - offset)));
            g.drawEllipse (juce::Rectangle<float> (ringRadius * 2.0f, ringRadius * 2.0f)
                               .withCentre (circle.getCentre()),
                           2.0f);
        }
    }

    // --- rim ---------------------------------------------------------------
    g.setColour (theme->isDark ? juce::Colours::white.withAlpha (0.16f)
                               : juce::Colours::black.withAlpha (0.10f));
    g.drawEllipse (circle.reduced (0.5f), 1.0f);

    // --- readout ------------------------------------------------------------
    auto& corrector = processor.getPitchCorrector();
    const auto voiced = corrector.isVoiced();
    const auto amount = amountParameter() != nullptr
                            ? amountParameter()->convertFrom0to1 (amountParameter()->getValue())
                            : 0.0f;

    // Dark text on the chrome in both themes: the orb itself is pale even
    // in Dark Liquid, so inverting it here would make it unreadable.
    const auto onOrb = juce::Colour (0xff15151c);

    auto textArea = circle.reduced (radius * 0.3f);

    g.setColour (onOrb);
    g.setFont (Fonts::display (radius * 0.40f));
    g.drawText (voiced ? PitchCorrector::noteName (midiNoteOf (corrector.getDetectedHz()))
                       : juce::String ("--"),
                textArea.removeFromTop (textArea.getHeight() * 0.45f),
                juce::Justification::centredBottom, false);

    g.setFont (Fonts::mono (radius * 0.15f));
    g.setColour (onOrb.withAlpha (0.65f));

    const auto cents = juce::roundToInt (corrector.getCentsOffset());
    g.drawText (voiced ? juce::String (cents >= 0 ? "+" : "") + juce::String (cents) + "c"
                       : juce::String ("no pitch"),
                textArea.removeFromTop (textArea.getHeight() * 0.45f),
                juce::Justification::centred, false);

    // In tracking mode the Amount knob still moves and still saves, it just
    // is not doing anything yet. Saying so is the difference between a
    // control that looks broken and one that is waiting.
    const auto tracking = processor.isLowLatency();

    g.setFont (Fonts::body (radius * 0.155f, true));
    g.setColour (tracking ? juce::Colour (0xffb26a00)
                          : (amount > 0.5f ? theme->accent.darker (0.3f)
                                           : onOrb.withAlpha (0.45f)));
    g.drawText (tracking ? juce::String ("TRACKING")
                         : (amount > 0.5f ? "AUTO " + juce::String (juce::roundToInt (amount)) + "%"
                                          : juce::String ("AUTO OFF")),
                textArea, juce::Justification::centredTop, false);
}

void LiquidOrb::resized()
{
    // The field image is allocated here and nowhere else, so the per-frame
    // path never touches the heap.
    const auto diameter = juce::jmin (getWidth(), getHeight());
    const auto wanted = juce::jlimit (64, 160, juce::roundToInt ((float) diameter * 0.55f));

    if (wanted != fieldSize || ! field.isValid())
    {
        field = juce::Image (juce::Image::ARGB, wanted, wanted, true);
        fieldSize = wanted;
    }
}

// ---------------------------------------------------------------------------
void LiquidOrb::mouseDown (const juce::MouseEvent&)
{
    dragMoved = false;

    if (auto* parameter = amountParameter())
    {
        dragStartAmount = parameter->convertFrom0to1 (parameter->getValue());
        parameter->beginChangeGesture();
    }

    if (auto* parameter = speedParameter())
    {
        dragStartSpeed = parameter->convertFrom0to1 (parameter->getValue());
        parameter->beginChangeGesture();
    }
}

void LiquidOrb::mouseDrag (const juce::MouseEvent& event)
{
    if (event.getDistanceFromDragStart() > 3)
        dragMoved = true;

    if (! dragMoved)
        return;

    // A full sweep of the orb's own height is the full range, so the gesture
    // scales with however large the orb has been drawn.
    const auto span = juce::jmax (60.0f, (float) getHeight());

    if (auto* parameter = amountParameter())
    {
        const auto delta = -(float) event.getDistanceFromDragStartY() / span * 100.0f;
        const auto wanted = juce::jlimit (0.0f, 100.0f, dragStartAmount + delta);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (wanted));
    }

    if (auto* parameter = speedParameter())
    {
        // Right is faster, which means a smaller retune time: hard to the
        // right is the snap, left is the glide.
        const auto delta = -(float) event.getDistanceFromDragStartX() / span * 100.0f;
        const auto wanted = juce::jlimit (0.0f, 100.0f, dragStartSpeed + delta);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (wanted));
    }
}

void LiquidOrb::mouseUp (const juce::MouseEvent& event)
{
    if (auto* parameter = amountParameter())
    {
        if (! dragMoved && event.getNumberOfClicks() < 2)
        {
            // Tap toggles, and remembers where it was so turning it back on
            // does not mean finding the old number again.
            const auto current = parameter->convertFrom0to1 (parameter->getValue());

            if (current > 0.5f)
            {
                restoreAmount = current;
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (0.0f));
            }
            else
            {
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (restoreAmount));
            }
        }

        parameter->endChangeGesture();
    }

    if (auto* parameter = speedParameter())
        parameter->endChangeGesture();
}

void LiquidOrb::mouseDoubleClick (const juce::MouseEvent&)
{
    showKeyScaleMenu();
}

void LiquidOrb::showKeyScaleMenu()
{
    auto* keyParameter = processor.getParameters().getParameter (ParamID::pitchKey);
    auto* scaleParameter = processor.getParameters().getParameter (ParamID::pitchScale);

    if (keyParameter == nullptr || scaleParameter == nullptr)
        return;

    const auto keys = PitchCorrector::keyNames();
    const auto scales = PitchCorrector::scaleNames();

    const auto currentKey = juce::roundToInt (keyParameter->convertFrom0to1 (keyParameter->getValue()));
    const auto currentScale = juce::roundToInt (scaleParameter->convertFrom0to1 (scaleParameter->getValue()));

    juce::PopupMenu keyMenu, scaleMenu;

    for (int i = 0; i < keys.size(); ++i)
        keyMenu.addItem (100 + i, keys[i], true, i == currentKey);

    for (int i = 0; i < scales.size(); ++i)
        scaleMenu.addItem (200 + i, scales[i], true, i == currentScale);

    juce::PopupMenu menu;
    menu.addSectionHeader ("Key");
    menu.addSubMenu ("Key: " + keys[currentKey], keyMenu);
    menu.addSubMenu ("Scale: " + scales[currentScale], scaleMenu);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
        [keyParameter, scaleParameter, numKeys = keys.size(), numScales = scales.size()] (int result)
        {
            if (result >= 100 && result < 100 + numKeys)
            {
                keyParameter->beginChangeGesture();
                keyParameter->setValueNotifyingHost (keyParameter->convertTo0to1 ((float) (result - 100)));
                keyParameter->endChangeGesture();
            }
            else if (result >= 200 && result < 200 + numScales)
            {
                scaleParameter->beginChangeGesture();
                scaleParameter->setValueNotifyingHost (scaleParameter->convertTo0to1 ((float) (result - 200)));
                scaleParameter->endChangeGesture();
            }
        });
}
} // namespace KVL
