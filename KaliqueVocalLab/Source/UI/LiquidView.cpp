#include "LiquidView.h"
#include "../ParameterIDs.h"
#include "../PitchCorrector.h"
#include "../PluginProcessor.h"

namespace KVL
{
namespace
{
    constexpr int topBarHeight = 54;
    constexpr int headerHeight = 86;
    constexpr int bubbleHeight = 126;
    constexpr int voiceHeight = 74;
    constexpr int drawerHeight = 290;
    constexpr int mainOrbSize = 180;
    constexpr int smallOrbSize = 72;      // 56 for the orb plus its caption

    struct DetailSpec { const char* paramId; const char* label; const char* tooltip; };

    const DetailSpec detailSpecs[] = {
        { ParamID::compThresh,      "Comp",       "Level at which the compressor starts working." },
        { ParamID::saturation,      "Saturation", "Analogue-style warmth and density." },
        { ParamID::airGain,         "Air",        "Shelf above 11 kHz: the sheen on a modern vocal." },
        { ParamID::width,           "Width",      "Spreads the effects, not the dry vocal." },
        { ParamID::gateThreshold,   "Gate",       "Silences the mic below this level between lines." },
        { ParamID::exciterAmount,   "Exciter",    "Generates new high harmonics rather than boosting." },
        { ParamID::parallelCompMix, "Parallel",   "Blends in a hard-squashed copy. New York style." },
        { ParamID::limiterCeiling,  "Limiter",    "The output can never exceed this level." }
    };
}

// ---------------------------------------------------------------------------
LiquidView::LiquidView (KaliqueVocalLabProcessor& p, const Theme& t)
    : processor (p), theme (&t), look (t), orb (p, t), bubbles (p, t), eqCurve (p)
{
    setLookAndFeel (&look);

    search.setTextToShowWhenEmpty ("Search presets", t.textFaint);
    search.setFont (Fonts::body (13.0f));
    search.setJustification (juce::Justification::centredLeft);
    search.setIndents (10, 0);
    search.setBorder ({ 0, 0, 0, 0 });
    search.onTextChange = [this] { bubbles.setFilter (search.getText().trim()); };
    addAndMakeVisible (search);

    lowLatencyButton.setClickingTogglesState (true);
    lowLatencyButton.setTooltip ("Tracking mode: drops the plug-in to zero latency so the singer "
                                 "hears themselves immediately. Pitch correction is off while it "
                                 "is on - the engine needs 512 samples to work with. Set it "
                                 "between takes, not during one: the host has to rebuild its "
                                 "delay compensation.");
    addAndMakeVisible (lowLatencyButton);

    lowLatencyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getParameters(), ParamID::lowLatency, lowLatencyButton);

    settingsButton.setTooltip ("Dark mode, Reduce Motion, Classic Mode.");
    settingsButton.onClick = [this] { if (onSettings) onSettings(); };
    addAndMakeVisible (settingsButton);

    detailsButton.setTooltip ("Comp, saturation, air, width, gate, exciter, parallel, limiter and the EQ.");
    detailsButton.onClick = [this] { setDetailsOpen (! detailsOpen); };
    addAndMakeVisible (detailsButton);

    talkButton.setButtonText ("Talk");
    talkButton.setTooltip ("Hold to send a ripple through the orb. No speech engine is built into this version.");
    addAndMakeVisible (talkButton);

    // The orb has to be hit-tested before the bubbles that may be dragged
    // over it, so it is added first and the bubble strip sits above.
    addAndMakeVisible (orb);
    addAndMakeVisible (bubbles);

    bubbles.getOrbCentre = [this]
    {
        return orb.getBounds().toFloat().getCentre()
               - juce::Point<float> ((float) bubbles.getX(), (float) bubbles.getY());
    };

    bubbles.getOrbRadius = [this] { return (float) orb.getWidth() * 0.5f; };

    bubbles.onLoad = [this] (const juce::String& id) { loadPreset (id); };

    bubbles.onMorph = [this] (const juce::String& id, float amount)
    {
        if (amount > 0.0f && processor.getCurrentPresetId().isNotEmpty())
            processor.beginMorph();

        processor.setMorph (id, amount);
    };

    bubbles.onMorphPreview = [this] (const juce::String&, float amount, juce::Colour colour)
    {
        orb.setMorphPreview (amount, colour);

        if (amount <= 0.0f)
            processor.endMorph();
    };

    const char* const effectIds[] = { ParamID::reverbMix, ParamID::delayMix,
                                      ParamID::chorusMix, ParamID::doublingMix };
    const char* const effectNames[] = { "Reverb", "Delay", "Chorus", "Double" };

    for (size_t i = 0; i < effectOrbs.size(); ++i)
    {
        effectOrbs[i] = std::make_unique<SmallOrb> (processor.getParameters(), effectIds[i],
                                                    effectNames[i], t.effectColour ((int) i), t);
        addAndMakeVisible (effectOrbs[i].get());
    }

    buildDetails();
    buildEffects();

    dynamicsPageButton.setClickingTogglesState (true);
    dynamicsPageButton.setToggleState (true, juce::dontSendNotification);
    dynamicsPageButton.onClick = [this] { setDrawerPage (0); };
    addChildComponent (dynamicsPageButton);

    effectsPageButton.setClickingTogglesState (true);
    effectsPageButton.onClick = [this] { setDrawerPage (1); };
    addChildComponent (effectsPageButton);

    addChildComponent (eqCurve);

    juce::Random random { 0x1d9f0b };

    for (size_t i = 0; i < blobs.size(); ++i)
        blobs[i] = { random.nextFloat(), random.nextFloat(),
                     0.28f + random.nextFloat() * 0.26f,
                     random.nextFloat() * juce::MathConstants<float>::twoPi,
                     0.035f + random.nextFloat() * 0.05f };

    lastFrameSeconds = juce::Time::getMillisecondCounterHiRes() * 0.001;

    // 60 Hz, as the spec asks. Every component's advance is a few floats and
    // a repaint; the orb's field is the only real work and it is a 100-odd
    // pixel square.
    startTimerHz (60);
}

LiquidView::~LiquidView()
{
    processor.getSpectrumTap().setActive (false);
    setLookAndFeel (nullptr);
}

int LiquidView::drawerExtraHeight()
{
    return drawerHeight;
}

void LiquidView::buildDetails()
{
    for (const auto& spec : detailSpecs)
    {
        auto slider = std::make_unique<MinimalSlider> (processor.getParameters(), spec.paramId,
                                                       spec.label, spec.tooltip, *theme);
        addChildComponent (slider.get());
        detailSliders.push_back (std::move (slider));
    }
}

void LiquidView::buildEffects()
{
    struct Spec { const char* id; const char* label; const char* tooltip; };

    const Spec specs[] = {
        { ParamID::chorusFeedback,  "Ch Fdbk",  "Feeds the chorus back into itself. Past about 60 % it starts to flange." },
        { ParamID::chorusSpread,    "Ch Spread","How far apart the chorus voices sit. At 0 they are all centred." },
        { ParamID::chorusLowCut,    "Ch LoCut", "Keeps the chorus off the bottom of the voice, where it only adds mud." },
        { ParamID::delayTimeMs,     "Dly Time", "Delay time when Division is Free. Ignored otherwise." },
        { ParamID::delayTone,       "Dly Tone", "Tilts the repeats: left darker each time round, right keeps the air." },
        { ParamID::delayWobble,     "Dly Wob",  "Tape flutter on the repeats." },
        { ParamID::delayDrive,      "Dly Drive","Saturation inside the feedback loop, so repeats degrade." },
        { ParamID::reverbDamping,   "Rv Damp",  "How fast the top of the tail dies, relative to the room type." },
        { ParamID::reverbWidth,     "Rv Width", "How wide the tail sits, relative to the room type." },
        { ParamID::reverbLowCut,    "Rv LoCut", "Takes the bottom off the tail." },
        { ParamID::reverbHighCut,   "Rv HiCut", "Takes the top off the tail. The quickest way to push a room back." },
        { ParamID::reverbMod,       "Rv Mod",   "Detunes the tail as it decays, so it breathes." },
        { ParamID::effectDuck,      "Duck",     "How far reverb and delay step aside while the vocal is singing." }
    };

    for (const auto& spec : specs)
    {
        auto slider = std::make_unique<MinimalSlider> (processor.getParameters(), spec.id,
                                                       spec.label, spec.tooltip, *theme);
        addChildComponent (slider.get());
        effectSliders.push_back (std::move (slider));
    }

    const char* const menuIds[] = { ParamID::chorusVoices, ParamID::delayDivision,
                                    ParamID::delayRouting };
    const char* const menuNames[] = { "Ch Voices", "Dly Div", "Dly Route" };
    const juce::StringArray menuItems[] = {
        { "2", "3", "4" },
        { "1/4", "1/4T", "1/8 dotted", "1/8", "1/8T", "1/16", "Free" },
        { "Auto", "Mono", "Ping-Pong" }
    };

    for (size_t i = 0; i < effectMenus.size(); ++i)
    {
        auto label = std::make_unique<juce::Label> (juce::String(), menuNames[i]);
        label->setFont (Fonts::body (11.0f));
        label->setJustificationType (juce::Justification::centredLeft);
        addChildComponent (label.get());
        effectMenuLabels[i] = std::move (label);

        auto box = std::make_unique<juce::ComboBox>();
        box->addItemList (menuItems[i], 1);
        addChildComponent (box.get());

        effectMenuAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
            processor.getParameters(), menuIds[i], *box);

        effectMenus[i] = std::move (box);
    }
}

void LiquidView::setDrawerPage (int page)
{
    drawerPage = juce::jlimit (0, 1, page);

    dynamicsPageButton.setToggleState (drawerPage == 0, juce::dontSendNotification);
    effectsPageButton.setToggleState (drawerPage == 1, juce::dontSendNotification);

    setDetailsOpen (detailsOpen);
}

void LiquidView::setTheme (const Theme& t)
{
    theme = &t;
    look.setTheme (t);
    backgroundDirty = true;

    orb.setTheme (t);
    bubbles.setTheme (t);

    for (size_t i = 0; i < effectOrbs.size(); ++i)
    {
        effectOrbs[i]->setTheme (t);
        effectOrbs[i]->setAccent (t.effectColour ((int) i));
    }

    for (auto& slider : detailSliders)
        slider->setTheme (t);

    for (auto& slider : effectSliders)
        slider->setTheme (t);

    for (auto& label : effectMenuLabels)
        if (label != nullptr)
            label->setColour (juce::Label::textColourId, t.textMuted);

    eqCurve.setTheme (&t);

    search.setColour (juce::TextEditor::backgroundColourId, t.card);
    search.setColour (juce::TextEditor::textColourId, t.text);
    search.setColour (juce::TextEditor::outlineColourId, t.cardBorder);
    search.setColour (juce::TextEditor::focusedOutlineColourId, t.accent);
    search.setColour (juce::TextEditor::highlightColourId, t.accent.withAlpha (0.25f));
    search.applyColourToAllText (t.text, true);

    repaint();
}

void LiquidView::setReduceMotion (bool shouldReduce)
{
    reduceMotion = shouldReduce;
    repaint();
}

void LiquidView::setDetailsOpen (bool shouldBeOpen)
{
    detailsOpen = shouldBeOpen;
    detailsButton.setButtonText (detailsOpen ? "Details  v" : "Details  ^");

    eqCurve.setVisible (detailsOpen);

    // The analyser only runs while it is on screen, which here means while
    // the drawer is open. Without this the EQ drew its curve over an empty
    // spectrum, because nothing had ever switched the tap on.
    processor.getSpectrumTap().setActive (detailsOpen);

    dynamicsPageButton.setVisible (detailsOpen);
    effectsPageButton.setVisible (detailsOpen);

    for (auto& slider : detailSliders)
        slider->setVisible (detailsOpen && drawerPage == 0);

    for (auto& slider : effectSliders)
        slider->setVisible (detailsOpen && drawerPage == 1);

    for (auto& box : effectMenus)
        if (box != nullptr)
            box->setVisible (detailsOpen && drawerPage == 1);

    for (auto& label : effectMenuLabels)
        if (label != nullptr)
            label->setVisible (detailsOpen && drawerPage == 1);

    // Opened and closed outright rather than slid: the window has to change
    // size to make room, and animating that would mean asking the host to
    // resize sixty times a second.
    detailsOpenAmount = detailsOpen ? 1.0f : 0.0f;

    if (onDrawerHeightChanged)
        onDrawerHeightChanged (detailsOpen ? drawerHeight : 0);

    resized();
}

void LiquidView::loadPreset (const juce::String& id)
{
    processor.endMorph();
    processor.loadPresetById (id);
    bubbles.refreshSelection();
    orb.flash (PresetBubbles::colourForPreset (id));
    orb.setMorphPreview (0.0f, juce::Colours::transparentBlack);
    repaint();
}

// ---------------------------------------------------------------------------
void LiquidView::timerCallback()
{
    refreshDisplays();
}

void LiquidView::refreshDisplays()
{
    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto elapsed = (float) juce::jlimit (0.001, 0.1, now - lastFrameSeconds);
    lastFrameSeconds = now;

    time += elapsed;

    const auto level = processor.getInputLevelDb();

    orb.advance (elapsed, level, reduceMotion);
    bubbles.advance (elapsed, reduceMotion);

    for (auto& effectOrb : effectOrbs)
        effectOrb->advance (elapsed, reduceMotion);

    if (detailsOpen)
        eqCurve.refresh();

    // Mic level for the voice pill, and the ripples it sends to the orb.
    listening = talkButton.isDown();

    const auto target = listening ? juce::jlimit (0.0f, 1.0f, (level + 48.0f) / 42.0f) : 0.0f;
    micLevel += (target - micLevel) * juce::jlimit (0.0f, 1.0f, 10.0f * elapsed);

    if (listening)
    {
        rippleCountdown -= elapsed;

        if (rippleCountdown <= 0.0f)
        {
            orb.addRipple (0.35f + 0.65f * micLevel);
            rippleCountdown = 0.45f;
        }
    }
    else
    {
        rippleCountdown = 0.0f;
    }

    // The header and the voice pill carry live values, so they are redrawn
    // every frame; the background is only redrawn when its blobs have
    // actually moved somewhere worth seeing. The orb, the bubbles and the
    // effect orbs repaint themselves.
    repaint (headerArea);
    repaint (voiceArea);

    if (reduceMotion)
        return;

    for (auto& blob : blobs)
        blob.phase += elapsed * blob.rate;

    backgroundAge += elapsed;

    if (backgroundAge >= 1.0f / 12.0f)
    {
        backgroundAge = 0.0f;
        backgroundDirty = true;
        repaint();
    }
}

// ---------------------------------------------------------------------------
juce::String LiquidView::subtitleText() const
{
    const auto& state = processor.getParameters();

    const auto valueOf = [&state] (const char* id) -> int
    {
        if (auto* parameter = state.getParameter (id))
            return juce::roundToInt (parameter->convertFrom0to1 (parameter->getValue()));

        return 0;
    };

    const auto keys = PitchCorrector::keyNames();
    const auto scales = PitchCorrector::scaleNames();
    const auto key = juce::jlimit (0, keys.size() - 1, valueOf (ParamID::pitchKey));
    const auto scale = juce::jlimit (0, scales.size() - 1, valueOf (ParamID::pitchScale));

    juce::String artist;

    if (const auto* preset = PresetLibrary::getPresetById (processor.getCurrentPresetId()))
        artist = preset->inspiredBy;

    juce::StringArray parts;

    if (artist.isNotEmpty())
        parts.add (artist);

    parts.add ("Auto " + juce::String (valueOf (ParamID::autotuneAmt)) + "%");
    parts.add ("Verb " + juce::String (valueOf (ParamID::reverbMix)) + "%");
    parts.add ("Key " + keys[key] + " " + scales[scale]);

    return parts.joinIntoString ("   \xe2\x80\xa2   ");
}

void LiquidView::renderBackground()
{
    if (! backgroundCache.isValid())
        return;

    juce::Graphics g (backgroundCache);

    const auto bounds = backgroundCache.getBounds().toFloat();

    g.fillAll (theme->background);

    for (size_t i = 0; i < blobs.size(); ++i)
    {
        const auto& blob = blobs[i];

        // Two different frequencies on the two axes, so the path is a
        // Lissajous figure rather than a circle anyone can follow.
        const auto x = (blob.x + 0.16f * std::sin (blob.phase)) * bounds.getWidth();
        const auto y = (blob.y + 0.13f * std::cos (blob.phase * 1.37f)) * bounds.getHeight();
        const auto radius = blob.radius * juce::jmin (bounds.getWidth(), bounds.getHeight());

        const auto colour = i == 0 ? theme->blobWarm
                                   : (i % 2 == 0 ? theme->blobCyan : theme->blobViolet);

        juce::ColourGradient gradient (colour.withAlpha (theme->blobOpacity), x, y,
                                       colour.withAlpha (0.0f), x + radius, y, true);
        g.setGradientFill (gradient);
        g.fillEllipse (x - radius, y - radius, radius * 2.0f, radius * 2.0f);
    }

    backgroundDirty = false;
}

void LiquidView::paint (juce::Graphics& g)
{
    if (backgroundDirty)
        renderBackground();

    if (backgroundCache.isValid())
        g.drawImageAt (backgroundCache, 0, 0);
    else
        g.fillAll (theme->background);

    // --- top bar ------------------------------------------------------------
    {
        auto bar = getLocalBounds().removeFromTop (topBarHeight).reduced (20, 0);

        g.setColour (theme->text);
        g.setFont (Fonts::display (17.0f));
        const auto titleWidth = juce::jmin (260, bar.getWidth() / 2);
        g.drawText ("KALIQUE VOCAL LAB", bar.removeFromLeft (titleWidth),
                    juce::Justification::centredLeft, false);

        // The version chip is the first thing to go when the window is
        // narrow: it is the only item up here that nobody needs.
        if (getWidth() >= 940)
        {
            g.setColour (theme->accent);
            g.setFont (Fonts::body (10.0f, true));
            g.drawText ("v0.7  MINIMAL LIQUID", bar.removeFromLeft (150),
                        juce::Justification::centredLeft, false);
        }

        // What the host is being told, beside the button that changes it.
        const auto milliseconds = processor.getLatencyMilliseconds();

        g.setColour (milliseconds < 0.05 ? theme->accent : theme->textMuted);
        g.setFont (Fonts::mono (10.0f));
        g.drawText (juce::String (milliseconds, 1) + " ms", latencyReadout,
                    juce::Justification::centredRight, false);
    }

    // --- header card --------------------------------------------------------
    {
        const auto card = headerArea.toFloat();

        g.setColour (theme->cardShadow);
        g.fillRoundedRectangle (card.translated (0.0f, 2.0f), theme->cardRadius);
        g.setColour (theme->card);
        g.fillRoundedRectangle (card, theme->cardRadius);
        g.setColour (theme->cardBorder);
        g.drawRoundedRectangle (card, theme->cardRadius, 1.0f);

        auto inner = headerArea.reduced (22, 14);

        juce::String name = "No preset";

        if (const auto* preset = PresetLibrary::getPresetById (processor.getCurrentPresetId()))
            name = preset->name;

        g.setColour (theme->text);
        g.setFont (Fonts::display (30.0f));
        g.drawText (name.toUpperCase(), inner.removeFromTop (36),
                    juce::Justification::centredLeft, false);

        g.setColour (theme->textMuted);
        g.setFont (Fonts::body (12.0f));
        g.drawText (subtitleText(), inner, juce::Justification::centredLeft, false);
    }

    // --- drawer -------------------------------------------------------------
    if (detailsOpenAmount > 0.002f)
    {
        const auto card = drawerArea.toFloat();

        g.setColour (theme->cardShadow);
        g.fillRoundedRectangle (card.translated (0.0f, -3.0f), theme->cardRadius);
        g.setColour (theme->card);
        g.fillRoundedRectangle (card, theme->cardRadius);
        g.setColour (theme->cardBorder);
        g.drawRoundedRectangle (card, theme->cardRadius, 1.0f);
    }

    // --- details summary ----------------------------------------------------
    if (! detailsOpen)
    {
        const auto& state = processor.getParameters();

        const auto valueText = [&state] (const char* id, const char* label)
        {
            if (auto* parameter = state.getParameter (id))
                return juce::String (label) + " "
                       + parameter->getText (parameter->getValue(), 12).trim();

            return juce::String();
        };

        juce::StringArray parts;
        parts.add (valueText (ParamID::compThresh, "Comp"));
        parts.add (valueText (ParamID::saturation, "Sat"));
        parts.add (valueText (ParamID::airGain, "Air"));
        parts.add (valueText (ParamID::width, "Width"));

        g.setColour (theme->textMuted);
        g.setFont (Fonts::body (11.0f));
        g.drawText (parts.joinIntoString ("    |    "),
                    detailsButton.getBounds().withX (detailsButton.getRight() + 14)
                                             .withWidth (getWidth() - detailsButton.getRight() - 40),
                    juce::Justification::centredLeft, false);
    }

    // --- voice pill ---------------------------------------------------------
    {
        const auto pill = voiceArea.toFloat().reduced (0.0f, 8.0f);
        const auto radius = pill.getHeight() * 0.5f;

        g.setColour (theme->cardShadow);
        g.fillRoundedRectangle (pill.translated (0.0f, 2.0f), radius);
        g.setColour (theme->card);
        g.fillRoundedRectangle (pill, radius);
        g.setColour (listening ? theme->accent : theme->cardBorder);
        g.drawRoundedRectangle (pill, radius, listening ? 2.0f : 1.0f);

        // The chrome mic orb, which swells with what the microphone hears.
        const auto micDiameter = pill.getHeight() - 12.0f;
        const auto mic = juce::Rectangle<float> (micDiameter, micDiameter)
                             .withCentre ({ pill.getX() + micDiameter * 0.5f + 6.0f,
                                            pill.getCentreY() })
                             .expanded (micLevel * 4.0f);

        juce::ColourGradient chrome (theme->orbHighlight, mic.getCentreX(), mic.getY(),
                                     theme->orbViolet, mic.getCentreX(), mic.getBottom(), false);
        chrome.addColour (0.5, theme->orbCyan);
        g.setGradientFill (chrome);
        g.fillEllipse (mic);

        if (listening)
        {
            g.setColour (theme->accent.withAlpha (0.5f));
            g.drawEllipse (mic.expanded (3.0f + micLevel * 6.0f), 1.5f);
        }

        auto text = pill.withTrimmedLeft (micDiameter + 20.0f).withTrimmedRight (140.0f);

        g.setColour (theme->text);
        g.setFont (Fonts::body (12.0f, true));
        g.drawText (listening ? "Listening" : "Voice",
                    text.removeFromTop (text.getHeight() * 0.5f),
                    juce::Justification::bottomLeft, false);

        g.setColour (theme->textMuted);
        g.setFont (Fonts::body (10.5f));
        g.drawText (listening
                        ? juce::String ("Ripples follow the mic. No speech engine in this build.")
                        : juce::String ("Voice commands are not implemented in this version."),
                    text, juce::Justification::topLeft, false);
    }
}

// ---------------------------------------------------------------------------
void LiquidView::layOutOrbs (juce::Rectangle<int> area)
{
    const auto centre = area.getCentre();
    const auto main = juce::jmin (mainOrbSize, juce::jmin (area.getWidth(), area.getHeight()) - 90);

    orb.setBounds (juce::Rectangle<int> (main, main).withCentre (centre));

    // A plain quadrant around the orb, read left to right and top to
    // bottom: Reverb, Delay, Chorus, Double. A ring placed by angle looked
    // tidy on paper and put Reverb - the one that gets touched most - at
    // the bottom left, which is the hardest corner to reach.
    const auto spread = (float) main * 0.5f + (float) smallOrbSize * 0.78f;
    const auto rise = (float) main * 0.32f + (float) smallOrbSize * 0.22f;

    const float offsets[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f },
                                  { -1.0f, 1.0f },  { 1.0f, 1.0f } };

    for (size_t i = 0; i < effectOrbs.size(); ++i)
    {
        const auto x = (float) centre.x + offsets[i][0] * spread;
        const auto y = (float) centre.y + offsets[i][1] * rise;

        effectOrbs[i]->setBounds (juce::Rectangle<int> (smallOrbSize, smallOrbSize + 16)
                                      .withCentre ({ juce::roundToInt (x), juce::roundToInt (y) }));
    }
}

void LiquidView::resized()
{
    auto bounds = getLocalBounds();

    // Full resolution, so drawing it is a straight blit rather than a
    // rescale of the whole window every frame. The gradients are only
    // rasterised twelve times a second, which is where the saving is.
    const auto cacheWidth = juce::jmax (1, getWidth());
    const auto cacheHeight = juce::jmax (1, getHeight());

    if (! backgroundCache.isValid()
        || backgroundCache.getWidth() != cacheWidth
        || backgroundCache.getHeight() != cacheHeight)
    {
        backgroundCache = juce::Image (juce::Image::RGB, cacheWidth, cacheHeight, false);
        backgroundDirty = true;
    }

    // --- top bar ------------------------------------------------------------
    {
        auto bar = bounds.removeFromTop (topBarHeight).reduced (20, 11);
        settingsButton.setBounds (bar.removeFromRight (84));
        bar.removeFromRight (8);
        lowLatencyButton.setBounds (bar.removeFromRight (104));
        bar.removeFromRight (6);
        latencyReadout = bar.removeFromRight (52);
        bar.removeFromRight (8);
        search.setBounds (bar.removeFromRight (juce::jmin (200, bar.getWidth() / 3)));
    }

    bounds.reduce (20, 0);

    headerArea = bounds.removeFromTop (headerHeight);
    bounds.removeFromTop (12);

    bubbleArea = bounds.removeFromTop (bubbleHeight);
    bubbles.setBounds (bubbleArea);

    voiceArea = bounds.removeFromBottom (voiceHeight);
    talkButton.setBounds (voiceArea.reduced (0, 8).removeFromRight (110).reduced (8, 10));

    // --- drawer -------------------------------------------------------------
    auto remaining = bounds;

    auto buttonRow = remaining.removeFromBottom (30);
    detailsButton.setBounds (buttonRow.removeFromLeft (110).reduced (0, 2));

    // Never take so much that the orb has nowhere to be: if the host refuses
    // the window growth the drawer gets what is spare and the orb keeps the
    // rest, rather than the orb vanishing.
    const auto drawn = detailsOpen
                           ? juce::jlimit (0, juce::jmax (0, remaining.getHeight() - 150),
                                           drawerHeight)
                           : 0;

    drawerArea = remaining.removeFromBottom (drawn);

    if (drawn > 20)
    {
        auto inner = drawerArea.reduced (18, 14);

        eqCurve.setBounds (inner.removeFromTop (juce::jmin (104, inner.getHeight() / 2)));
        inner.removeFromTop (6);

        auto pageRow = inner.removeFromTop (22);
        dynamicsPageButton.setBounds (pageRow.removeFromLeft (92));
        pageRow.removeFromLeft (6);
        effectsPageButton.setBounds (pageRow.removeFromLeft (168));
        inner.removeFromTop (6);

        if (drawerPage == 0)
        {
            // Two columns of four: eight thin sliders read faster as two
            // short columns than as one long one.
            const auto rowHeight = juce::jmax (16, inner.getHeight() / 4);
            auto left = inner.removeFromLeft (inner.getWidth() / 2 - 10);
            auto right = inner.removeFromRight (left.getWidth());

            for (size_t i = 0; i < detailSliders.size(); ++i)
            {
                auto& column = i < 4 ? left : right;
                detailSliders[i]->setBounds (column.removeFromTop (rowHeight).reduced (0, 2));
            }
        }
        else
        {
            // Three columns, one per effect, so a column is a thing.
            const auto columnWidth = inner.getWidth() / 3;
            auto chorusColumn = inner.removeFromLeft (columnWidth).reduced (0, 0);
            inner.removeFromLeft (10);
            auto delayColumn = inner.removeFromLeft (columnWidth - 10).reduced (0, 0);
            inner.removeFromLeft (10);
            auto reverbColumn = inner;

            const auto rowHeight = juce::jmax (15, inner.getHeight() / 6);

            const auto place = [rowHeight] (juce::Rectangle<int>& column, juce::Component* c)
            {
                if (c != nullptr)
                    c->setBounds (column.removeFromTop (rowHeight).reduced (0, 1));
            };

            const auto placeMenu = [rowHeight] (juce::Rectangle<int>& column,
                                                juce::Component* label, juce::Component* box)
            {
                auto row = column.removeFromTop (rowHeight).reduced (0, 1);

                if (label != nullptr)
                    label->setBounds (row.removeFromLeft (72));

                if (box != nullptr)
                    box->setBounds (row);
            };

            placeMenu (chorusColumn, effectMenuLabels[0].get(), effectMenus[0].get());
            for (int i = 0; i < 3; ++i)
                place (chorusColumn, effectSliders[(size_t) i].get());

            placeMenu (delayColumn, effectMenuLabels[1].get(), effectMenus[1].get());
            placeMenu (delayColumn, effectMenuLabels[2].get(), effectMenus[2].get());
            for (int i = 3; i < 7; ++i)
                place (delayColumn, effectSliders[(size_t) i].get());

            for (int i = 7; i < 13; ++i)
                place (reverbColumn, effectSliders[(size_t) i].get());
        }
    }

    orbArea = remaining;
    layOutOrbs (orbArea);
}
} // namespace KVL
