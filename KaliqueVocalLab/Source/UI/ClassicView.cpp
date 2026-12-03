#include "ClassicView.h"

namespace KVL
{
namespace
{
    struct KnobSpec { const char* paramId; const char* label; const char* tooltip; };

    /**
        The eight controls that get touched on every vocal.

        Chosen by frequency of use, not by signal order: Tune and De-Ess are
        the two most-moved controls on a rap vocal and they sit at opposite
        ends of the chain, so a layout that followed the chain would bury
        both.
    */
    const KnobSpec mainSpecs[] = {
        { ParamID::inputGain,    "Input",      "Level into the chain. Aim for peaks around -6 dB." },
        { ParamID::highPass,     "High Pass",  "Removes rumble and proximity boom below this frequency." },
        { ParamID::deesser,      "De-Ess",     "Tames harsh S and T sounds around 6 kHz." },
        { ParamID::compThresh,   "Comp",       "Level at which the compressor starts working." },
        { ParamID::saturation,   "Saturation", "Analogue-style warmth and density. Subtle below 30%." },
        { ParamID::presenceGain, "Presence",   "Cut or boost 4 kHz: intelligibility and bite." },
        { ParamID::airGain,      "Air",        "Shelf above 11 kHz: the sheen on a modern vocal." },
        { ParamID::outputGain,   "Output",     "Final level, before the ceiling limiter." }
    };

    /**
        Space, as a flat twelve laid out seven across.

        Reverb first because it is the decision - how far back is the vocal -
        and the chorus and doubling row second because those are the ones
        that get dialled in once and left alone.
    */
    const KnobSpec spaceSpecs[] = {
        { ParamID::reverbMix,        "Reverb",    "How much room is mixed in behind the vocal." },
        { ParamID::reverbDecay,      "Decay",     "How long the room rings on." },
        { ParamID::reverbPreDelayMs, "Pre-Delay", "Delay before the room starts, so words stay clear." },
        { ParamID::delayMix,         "Delay",     "Dotted-eighth echo, synced to the host tempo." },
        { ParamID::delayFeedback,    "Feedback",  "How many times the echo repeats. Capped at 50%." },
        { ParamID::width,            "Width",     "Spreads the effects, not the dry vocal." },
        { ParamID::chorusMix,        "Chorus",    "Modulated thickening. A little goes a long way." },
        { ParamID::chorusRateHz,     "Rate",      "Speed of the chorus modulation." },
        { ParamID::chorusDepth,      "Depth",     "Depth of the chorus modulation." },
        { ParamID::doublingMix,      "Double",    "A detuned, delayed second take panned opposite." },
        { ParamID::doublingDetune,   "Detune",    "How far the double sits from the original pitch." },
        { ParamID::doublingDelayMs,  "Dbl Delay", "How far behind the original the double sits." }
    };

    /** Dynamics: nine knobs and the auto-gain switch, five across. */
    const KnobSpec dynamicsSpecs[] = {
        { ParamID::gateThreshold,   "Gate",      "Silences the mic below this level between lines." },
        { ParamID::compRatio,       "Ratio",     "How hard the compressor pulls once over threshold." },
        { ParamID::compAttack,      "Attack",    "How fast it reacts. Short keeps consonants in check." },
        { ParamID::compRelease,     "Release",   "How fast it lets go. Long is smoother." },
        { ParamID::parallelCompMix, "Parallel",  "Blends in a hard-squashed copy. New York style." },
        { ParamID::exciterAmount,   "Exciter",   "Generates new high harmonics rather than boosting." },
        { ParamID::limiterCeiling,  "Ceiling",   "The output can never exceed this level." },
        { ParamID::lowGain,         "Low",       "Shelf at 200 Hz: chest and weight." },
        { ParamID::lowMidGain,      "Low Mid",   "Peak at 350 Hz: cut to clear boxiness." }
    };

    /**
        The FX tab: everything the three time effects gained in 0.8.0.

        Grouped by effect rather than by control type, three rows of six,
        because nobody reaches for "all the feedback controls" - they reach
        for "the delay".
    */
    const KnobSpec fxChorusSpecs[] = {
        { ParamID::chorusFeedback, "Feedback",  "Feeds the chorus back into itself. Past about 60 % it starts to flange." },
        { ParamID::chorusSpread,   "Spread",    "How far apart the chorus voices sit in the stereo field. At 0 they are all centred." },
        { ParamID::chorusLowCut,   "Low Cut",   "Keeps the chorus off the bottom of the voice, where it only adds mud." }
    };

    const KnobSpec fxDelaySpecs[] = {
        { ParamID::delayTimeMs,    "Time",      "Delay time when Division is set to Free. Ignored otherwise." },
        { ParamID::delayTone,      "Tone",      "Tilts the repeats. Left is darker each time round, right keeps the air on them." },
        { ParamID::delayWobble,    "Wobble",    "Tape flutter on the repeats. A little is warmth, a lot is a broken machine." },
        { ParamID::delayDrive,     "Drive",     "Saturation inside the feedback loop, so each repeat is dirtier than the last." }
    };

    const KnobSpec fxReverbSpecs[] = {
        { ParamID::reverbDamping,  "Damping",   "How fast the top of the tail dies away, relative to what the room type does." },
        { ParamID::reverbWidth,    "Width",     "How wide the tail sits, relative to what the room type does." },
        { ParamID::reverbLowCut,   "Low Cut",   "Takes the bottom off the tail so the reverb does not fight the voice." },
        { ParamID::reverbHighCut,  "High Cut",  "Takes the top off the tail. The quickest way to put a room further away." },
        { ParamID::reverbMod,      "Mod",       "Detunes the tail slightly as it decays, so it breathes instead of sitting still." },
        { ParamID::effectDuck,     "Duck",      "How far the reverb and delay step aside while the vocal is actually singing." }
    };

    /**
        Lays out one row of a fixed-column grid.

        Columns, not available width, so the rows of a tab line up with each
        other even when one of them is short: a cell left empty keeps its
        place instead of letting the others spread into it.
    */
    void layoutRow (juce::Rectangle<int> row, int columns,
                    const std::vector<std::unique_ptr<ParameterKnob>>& knobs,
                    int firstKnob, int knobCount,
                    juce::Component* trailingControl = nullptr,
                    int trailingColumn = -1,
                    juce::Component* secondControl = nullptr,
                    int secondColumn = -1,
                    juce::Component* caption = nullptr)
    {
        if (columns <= 0)
            return;

        const auto cellWidth = row.getWidth() / columns;
        auto knobIndex = firstKnob;

        // A caption owns the first cell outright. Two of the FX rows have a
        // knob called Low Cut and nothing else would say which was the
        // chorus and which the reverb.
        if (caption != nullptr)
        {
            caption->setBounds (row.removeFromLeft (cellWidth).reduced (6, 0));
            columns -= 1;
        }

        for (int column = 0; column < columns; ++column)
        {
            auto cell = row.removeFromLeft (column == columns - 1 ? row.getWidth() : cellWidth);

            auto* placed = (trailingControl != nullptr && column == trailingColumn)
                               ? trailingControl
                               : ((secondControl != nullptr && column == secondColumn)
                                      ? secondControl : nullptr);

            if (placed != nullptr)
            {
                // A menu or a switch is not a knob: it gets the cell's middle
                // rather than its full height, so it sits on the knobs' axis.
                auto inner = cell.reduced (4, 0);
                inner = inner.withSizeKeepingCentre (inner.getWidth(), 42);
                placed->setBounds (inner.removeFromBottom (24));
                continue;
            }

            if (knobIndex < firstKnob + knobCount && (size_t) knobIndex < knobs.size())
                knobs[(size_t) knobIndex++]->setBounds (cell.reduced (2));
        }
    }
}

// ---------------------------------------------------------------------------
ClassicView::ClassicView (KaliqueVocalLabProcessor& p)
    : processor (p), eqCurve (p)
{
    setLookAndFeel (&lookAndFeel);

    title.setFont (juce::Font { 16.0f }.boldened());
    title.setColour (juce::Label::textColourId, Palette::accent);
    addAndMakeVisible (title);

    presetSearch.setTextToShowWhenEmpty ("filter presets", Palette::textDim);
    presetSearch.setTooltip ("Type to narrow the preset list, for example \"trap\" or \"Drake\".");
    presetSearch.onTextChange = [this] { rebuildPresetMenu(); };
    presetSearch.onReturnKey = [this]
    {
        if (presetMenu.getNumItems() > 0 && presetMenu.getSelectedId() == 0)
        {
            presetMenu.setSelectedItemIndex (0);
            presetMenuChanged();
        }
    };
    addAndMakeVisible (presetSearch);

    presetMenu.setTooltip ("36 factory presets plus anything you save. Up and down arrows step through them.");
    presetMenu.onChange = [this] { presetMenuChanged(); };
    addAndMakeVisible (presetMenu);

    abButton.setTooltip ("Switch between the A and B snapshots.");
    abButton.onClick = [this] { toggleAB(); };
    addAndMakeVisible (abButton);

    copyButton.setTooltip ("Copy the current settings into the other snapshot, so you can A/B a change.");
    copyButton.onClick = [this] { copyToOtherSlot(); };
    addAndMakeVisible (copyButton);

    saveButton.setTooltip ("Save these settings as a user preset in Documents/Kalique Vocal Lab/Presets.");
    saveButton.onClick = [this] { saveUserPreset(); };
    addAndMakeVisible (saveButton);

    bypassButton.setTooltip ("Bypass the whole plug-in. The space bar does the same thing.");
    addAndMakeVisible (bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getParameters(), ParamID::bypass, bypassButton);

    lowLatencyButton.setTooltip ("Tracking mode: zero latency for recording, with pitch "
                                 "correction off while it is on. Set it between takes.");
    addAndMakeVisible (lowLatencyButton);
    lowLatencyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getParameters(), ParamID::lowLatency, lowLatencyButton);

    // --- Pitch --------------------------------------------------------------
    addAndMakeVisible (pitchPanel);
    pitchPanel.addAndMakeVisible (pitchReadout);

    tuneAmountKnob = std::make_unique<ParameterKnob> (
        processor.getParameters(), ParamID::autotuneAmt, "Amount",
        "How much of the detected error is corrected. 100% snaps to the scale.");
    retuneSpeedKnob = std::make_unique<ParameterKnob> (
        processor.getParameters(), ParamID::autotuneSpeed, "Retune",
        "0 ms is the hard T-Pain snap. 40 ms glides between notes naturally.");
    formantKnob = std::make_unique<ParameterKnob> (
        processor.getParameters(), ParamID::formantShift, "Formant",
        "Shifts vocal tract resonance independently of pitch. 0 keeps the natural voice.");

    for (auto* knob : { tuneAmountKnob.get(), retuneSpeedKnob.get(), formantKnob.get() })
        pitchPanel.addAndMakeVisible (knob);

    keyLabel.setFont (11.0f);
    keyLabel.setColour (juce::Label::textColourId, Palette::textDim);
    scaleLabel.setFont (11.0f);
    scaleLabel.setColour (juce::Label::textColourId, Palette::textDim);
    pitchPanel.addAndMakeVisible (keyLabel);
    pitchPanel.addAndMakeVisible (scaleLabel);

    keyMenu.addItemList (PitchCorrector::keyNames(), 1);
    keyMenu.setTooltip ("The key of the song. Pitch correction snaps to notes in this key.");
    pitchPanel.addAndMakeVisible (keyMenu);
    keyAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getParameters(), ParamID::pitchKey, keyMenu);

    scaleMenu.addItemList (PitchCorrector::scaleNames(), 1);
    scaleMenu.setTooltip ("Chromatic allows every note. Pentatonic is the safest for melodic rap.");
    pitchPanel.addAndMakeVisible (scaleMenu);
    scaleAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getParameters(), ParamID::pitchScale, scaleMenu);

    // --- Tabs ---------------------------------------------------------------
    tabs.setTabBarDepth (26);
    tabs.setOutline (0);
    tabs.addTab ("Main", Palette::background, &mainTab, false);
    tabs.addTab ("Space", Palette::background, &spaceTab, false);
    tabs.addTab ("Dynamics", Palette::background, &dynamicsTab, false);
    tabs.addTab ("FX", Palette::background, &fxTab, false);
    tabs.setColour (juce::TabbedComponent::backgroundColourId, Palette::background);
    tabs.setColour (juce::TabbedComponent::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (tabs);

    const auto build = [this] (juce::Component& parent,
                               std::vector<std::unique_ptr<ParameterKnob>>& into,
                               const KnobSpec* specs, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
        {
            into.push_back (std::make_unique<ParameterKnob> (
                processor.getParameters(), specs[i].paramId, specs[i].label, specs[i].tooltip));
            parent.addAndMakeVisible (into.back().get());
        }
    };

    build (mainTab, mainKnobs, mainSpecs, std::size (mainSpecs));
    build (spaceTab, spaceKnobs, spaceSpecs, std::size (spaceSpecs));
    build (dynamicsTab, dynamicsKnobs, dynamicsSpecs, std::size (dynamicsSpecs));
    build (fxTab, fxKnobs, fxChorusSpecs, std::size (fxChorusSpecs));
    build (fxTab, fxKnobs, fxDelaySpecs, std::size (fxDelaySpecs));
    build (fxTab, fxKnobs, fxReverbSpecs, std::size (fxReverbSpecs));

    {
        const char* const menuIds[] = { ParamID::chorusVoices, ParamID::delayDivision,
                                        ParamID::delayRouting };
        const char* const menuNames[] = { "Voices", "Division", "Routing" };
        const char* const menuTips[] = {
            "How many chorus voices run at once. More is thicker.",
            "What note the delay repeats on. Free hands it to the Time knob.",
            "Auto follows Width, which is how it has always behaved. Mono and Ping-Pong override it."
        };
        const juce::StringArray menuItems[] = {
            { "2", "3", "4" },
            { "1/4", "1/4T", "1/8 dotted", "1/8", "1/8T", "1/16", "Free" },
            { "Auto", "Mono", "Ping-Pong" }
        };

        const char* const captions[] = { "CHORUS", "DELAY", "REVERB" };

        for (size_t i = 0; i < fxRowCaptions.size(); ++i)
        {
            auto caption = std::make_unique<juce::Label> (juce::String(), captions[i]);
            caption->setFont (juce::Font { 10.0f }.boldened());
            caption->setColour (juce::Label::textColourId, Palette::accent);
            caption->setJustificationType (juce::Justification::centredLeft);
            fxTab.addAndMakeVisible (caption.get());
            fxRowCaptions[i] = std::move (caption);
        }

        for (size_t i = 0; i < fxMenus.size(); ++i)
        {
            auto label = std::make_unique<juce::Label> (juce::String(), menuNames[i]);
            label->setFont (11.0f);
            label->setColour (juce::Label::textColourId, Palette::textDim);
            label->setJustificationType (juce::Justification::centred);
            fxTab.addAndMakeVisible (label.get());
            fxMenuLabels[i] = std::move (label);

            auto box = std::make_unique<juce::ComboBox>();
            box->addItemList (menuItems[i], 1);
            box->setTooltip (menuTips[i]);
            fxTab.addAndMakeVisible (box.get());

            juce::ignoreUnused (menuTips);

            fxMenuAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                processor.getParameters(), menuIds[i], *box);

            fxMenus[i] = std::move (box);
        }
    }

    reverbTypeLabel.setFont (11.0f);
    reverbTypeLabel.setColour (juce::Label::textColourId, Palette::textDim);
    spaceTab.addAndMakeVisible (reverbTypeLabel);

    reverbTypeMenu.addItemList ({ "Hall", "Plate", "Room", "Spring" }, 1);
    reverbTypeMenu.setTooltip ("Hall is big and soft. Plate is dense and bright. Room is tight. Spring is retro.");
    spaceTab.addAndMakeVisible (reverbTypeMenu);
    reverbTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getParameters(), ParamID::reverbType, reverbTypeMenu);

    autoGainButton.setTooltip ("Normalises the input towards -12 dB before the chain, so presets land the same on any take.");
    dynamicsTab.addAndMakeVisible (autoGainButton);
    autoGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getParameters(), ParamID::autoGain, autoGainButton);

    // --- Meters and EQ ------------------------------------------------------
    addAndMakeVisible (metersPanel);

    for (auto* meter : { &inputMeter, &gainReductionMeter, &outputMeter })
        metersPanel.addAndMakeVisible (meter);

    inputMeter.setSource ([this] { return processor.getInputLevelDb(); });
    outputMeter.setSource ([this] { return processor.getOutputLevelDb(); });
    gainReductionMeter.setSource ([this] { return processor.getGainReductionDb(); });

    addAndMakeVisible (eqPanel);
    eqPanel.addAndMakeVisible (eqCurve);

    dynHeading.setFont (juce::Font { 9.0f }.boldened());
    dynHeading.setColour (juce::Label::textColourId, Palette::textDim);
    dynHeading.setJustificationType (juce::Justification::centredLeft);
    eqPanel.addAndMakeVisible (dynHeading);

    const char* const dynIds[] = { ParamID::dynLow, ParamID::dynLowMid,
                                   ParamID::dynPresence, ParamID::dynAir };
    const char* const dynNames[] = { "Low", "Low Mid", "Presence", "Air" };
    const char* const dynTips[] = {
        "How much the Low shelf follows the signal. At 0 it is a fixed shelf; turn it up and a cut only deepens on boomy notes.",
        "How much the Low Mid band follows the signal. The usual one: a 350 Hz cut that only happens when the vocal goes boxy.",
        "How much the Presence band follows the signal. Turn it up and a 4 kHz lift backs off on already-bright lines.",
        "How much the Air shelf follows the signal. Turn it up and the top lift withdraws on sibilance instead of feeding it."
    };

    for (size_t i = 0; i < dynSliders.size(); ++i)
    {
        auto label = std::make_unique<juce::Label> (juce::String(), dynNames[i]);
        label->setFont (9.0f);
        label->setColour (juce::Label::textColourId, Palette::textDim);
        label->setJustificationType (juce::Justification::centredLeft);
        eqPanel.addAndMakeVisible (label.get());
        dynLabels[i] = std::move (label);

        auto slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal,
                                                      juce::Slider::TextBoxRight);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 36, 14);
        slider->setTooltip (dynTips[i]);
        eqPanel.addAndMakeVisible (slider.get());

        dynAttachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.getParameters(), dynIds[i], *slider);

        dynSliders[i] = std::move (slider);
    }

    presetDescription.setFont (11.0f);
    presetDescription.setColour (juce::Label::textColourId, Palette::textDim);
    presetDescription.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (presetDescription);

    footer.setFont (10.0f);
    footer.setColour (juce::Label::textColourId, Palette::textDim);
    footer.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (footer);

    // The analyser only runs while there is a window to draw it in.
    processor.getSpectrumTap().setActive (true);

    rebuildPresetMenu();

    slotA = processor.getParameters().copyState();
    slotB = slotA.createCopy();

    addKeyListener (this);
    setWantsKeyboardFocus (true);

    // The window's size and resize limits belong to the editor shell, which
    // owns the window and has to agree them with the other view.
    startTimerHz (30);
}

ClassicView::~ClassicView()
{
    processor.getSpectrumTap().setActive (false);
    removeKeyListener (this);
    setLookAndFeel (nullptr);
}

// ---------------------------------------------------------------------------
void ClassicView::rebuildPresetMenu()
{
    const auto filter = presetSearch.getText().trim();

    presetMenu.clear (juce::dontSendNotification);
    presetIdsInMenu.clear();

    const auto matches = [&filter] (const Preset& preset)
    {
        return filter.isEmpty()
               || preset.name.containsIgnoreCase (filter)
               || preset.inspiredBy.containsIgnoreCase (filter)
               || preset.description.containsIgnoreCase (filter);
    };

    auto id = 1;

    for (const auto& preset : PresetLibrary::getAllPresets())
    {
        if (! matches (preset))
            continue;

        presetMenu.addItem (preset.getDisplayName(), id++);
        presetIdsInMenu.add (preset.id);
    }

    const auto userPresets = PresetLibrary::loadUserPresets();

    if (! userPresets.empty())
    {
        presetMenu.addSeparator();
        presetMenu.addSectionHeading ("My Presets");

        for (const auto& preset : userPresets)
        {
            if (! matches (preset))
                continue;

            presetMenu.addItem (preset.name, id++);
            presetIdsInMenu.add (preset.id);
        }
    }

    const auto current = processor.getCurrentPresetId();
    const auto index = presetIdsInMenu.indexOf (current);

    if (index >= 0)
        presetMenu.setSelectedItemIndex (index, juce::dontSendNotification);
    else
        presetMenu.setText (current.isEmpty() ? "Select a preset" : current,
                            juce::dontSendNotification);
}

void ClassicView::presetMenuChanged()
{
    const auto index = presetMenu.getSelectedItemIndex();

    if (! juce::isPositiveAndBelow (index, presetIdsInMenu.size()))
        return;

    const auto id = presetIdsInMenu[index];
    processor.loadPresetById (id);

    if (const auto* preset = PresetLibrary::getPresetById (id))
        presetDescription.setText (preset->description, juce::dontSendNotification);
    else
        presetDescription.setText ({}, juce::dontSendNotification);
}

void ClassicView::stepPreset (int delta)
{
    if (presetIdsInMenu.isEmpty())
        return;

    const auto current = presetMenu.getSelectedItemIndex();
    const auto next = juce::jlimit (0, presetIdsInMenu.size() - 1,
                                    (current < 0 ? 0 : current) + delta);

    presetMenu.setSelectedItemIndex (next);
}

void ClassicView::saveUserPreset()
{
    // The window is owned by the editor and deleted when it is dismissed, so
    // closing the plug-in with the dialog open cannot leave it behind.
    auto* window = new juce::AlertWindow ("Save User Preset",
                                          "Name this preset. It is written to "
                                          + PresetLibrary::getUserPresetDirectory().getFullPathName(),
                                          juce::MessageBoxIconType::NoIcon, this);

    window->addTextEditor ("name", "My Vocal", "Name:");
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [this, window] (int result)
        {
            const auto name = window->getTextEditorContents ("name");
            std::unique_ptr<juce::AlertWindow> owner (window);

            if (result != 1 || name.trim().isEmpty())
                return;

            if (PresetLibrary::saveUserPreset (name, processor.captureCurrentValues()))
            {
                processor.setCurrentPresetId ("user-" + name.trim().toLowerCase()
                                                            .replaceCharacter (' ', '-'));
                // The analyser only runs while there is a window to draw it in.
    processor.getSpectrumTap().setActive (true);

    rebuildPresetMenu();
            }
        }), false);
}

void ClassicView::toggleAB()
{
    auto& target = usingSlotA ? slotA : slotB;
    target = processor.getParameters().copyState();

    usingSlotA = ! usingSlotA;

    const auto& source = usingSlotA ? slotA : slotB;

    if (source.isValid())
        processor.getParameters().replaceState (source.createCopy());

    abButton.setButtonText (usingSlotA ? "A" : "B");
    copyButton.setButtonText (usingSlotA ? "A>B" : "B>A");
}

void ClassicView::copyToOtherSlot()
{
    const auto state = processor.getParameters().copyState();

    if (usingSlotA)
        slotB = state.createCopy();
    else
        slotA = state.createCopy();
}

// ---------------------------------------------------------------------------
bool ClassicView::keyPressed (const juce::KeyPress& key, juce::Component*)
{
    if (key.isKeyCode (juce::KeyPress::upKey))
    {
        stepPreset (-1);
        return true;
    }

    if (key.isKeyCode (juce::KeyPress::downKey))
    {
        stepPreset (1);
        return true;
    }

    if (key.isKeyCode (juce::KeyPress::spaceKey))
    {
        // Deliberately not forwarded to the host: inside the plug-in window
        // the space bar is the bypass, which is what a producer comparing a
        // setting reaches for.
        bypassButton.setToggleState (! bypassButton.getToggleState(), juce::sendNotification);
        return true;
    }

    return false;
}

void ClassicView::timerCallback()
{
    refreshDisplays();
}

void ClassicView::refreshDisplays()
{
    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto elapsed = lastTimerSeconds > 0.0 ? juce::jlimit (0.001, 0.2, now - lastTimerSeconds)
                                                : 1.0 / 30.0;
    lastTimerSeconds = now;

    inputMeter.refresh (elapsed);
    outputMeter.refresh (elapsed);
    gainReductionMeter.refresh (elapsed);
    eqCurve.refresh();

    auto& corrector = processor.getPitchCorrector();
    pitchReadout.setValues (corrector.getDetectedHz(), corrector.getTargetHz(),
                            corrector.getCentsOffset(), corrector.isVoiced());
}

// ---------------------------------------------------------------------------
void ClassicView::paint (juce::Graphics& g)
{
    g.fillAll (Palette::background);

    g.setColour (Palette::panel);
    g.fillRect (0, 0, getWidth(), 42);
    g.setColour (Palette::outline);
    g.fillRect (0, 41, getWidth(), 1);
}

void ClassicView::resized()
{
    auto bounds = getLocalBounds();

    // --- Top bar ------------------------------------------------------------
    auto top = bounds.removeFromTop (42).reduced (8, 6);

    title.setBounds (top.removeFromLeft (170));
    bypassButton.setBounds (top.removeFromRight (70));
    top.removeFromRight (4);
    lowLatencyButton.setBounds (top.removeFromRight (70));
    top.removeFromRight (4);
    saveButton.setBounds (top.removeFromRight (52));
    top.removeFromRight (4);
    copyButton.setBounds (top.removeFromRight (46));
    top.removeFromRight (2);
    abButton.setBounds (top.removeFromRight (30));
    top.removeFromRight (8);
    presetSearch.setBounds (top.removeFromRight (juce::jmin (110, top.getWidth() / 3)));
    top.removeFromRight (4);
    presetMenu.setBounds (top);

    // --- Footer -------------------------------------------------------------
    auto footerArea = bounds.removeFromBottom (18).reduced (8, 2);
    footer.setBounds (footerArea.removeFromRight (juce::jmin (330, footerArea.getWidth())));
    presetDescription.setBounds (footerArea);

    bounds.reduce (8, 6);

    // --- Right column: meters -----------------------------------------------
    metersPanel.setBounds (bounds.removeFromRight (84));
    bounds.removeFromRight (8);

    auto meterArea = metersPanel.getContentBounds();
    const auto meterWidth = meterArea.getWidth() / 3;
    inputMeter.setBounds (meterArea.removeFromLeft (meterWidth));
    gainReductionMeter.setBounds (meterArea.removeFromLeft (meterWidth));
    outputMeter.setBounds (meterArea);

    // --- Pitch strip across the top of the working area ---------------------
    pitchPanel.setBounds (bounds.removeFromTop (96));
    bounds.removeFromTop (8);

    auto pitchArea = pitchPanel.getContentBounds();

    auto readoutColumn = pitchArea.removeFromLeft (juce::jmax (150, pitchArea.getWidth() / 3));
    pitchReadout.setBounds (readoutColumn.removeFromTop (46));

    auto menuRow = readoutColumn;
    keyLabel.setBounds (menuRow.removeFromLeft (26));
    keyMenu.setBounds (menuRow.removeFromLeft (54).reduced (0, 2));
    menuRow.removeFromLeft (6);
    scaleLabel.setBounds (menuRow.removeFromLeft (34));
    scaleMenu.setBounds (menuRow.reduced (0, 2));

    pitchArea.removeFromLeft (8);

    const auto pitchKnobWidth = pitchArea.getWidth() / 3;
    tuneAmountKnob->setBounds (pitchArea.removeFromLeft (pitchKnobWidth).reduced (2, 0));
    retuneSpeedKnob->setBounds (pitchArea.removeFromLeft (pitchKnobWidth).reduced (2, 0));
    formantKnob->setBounds (pitchArea.reduced (2, 0));

    // --- EQ along the bottom of the working area ----------------------------
    //
    // Takes a share of the height rather than a fixed strip, so making the
    // window taller makes the EQ more usable instead of just spreading the
    // knobs out.
    const auto eqHeight = juce::jlimit (100, 230, juce::roundToInt (bounds.getHeight() * 0.42f));
    eqPanel.setBounds (bounds.removeFromBottom (eqHeight));
    bounds.removeFromBottom (8);

    auto eqArea = eqPanel.getContentBounds();

    auto dynRow = eqArea.removeFromBottom (juce::jmin (26, eqArea.getHeight() / 4));
    eqArea.removeFromBottom (4);
    eqCurve.setBounds (eqArea);

    dynHeading.setBounds (dynRow.removeFromLeft (52));

    const auto dynCell = dynRow.getWidth() / (int) dynSliders.size();

    for (size_t i = 0; i < dynSliders.size(); ++i)
    {
        auto cell = dynRow.removeFromLeft (i + 1 == dynSliders.size() ? dynRow.getWidth()
                                                                      : dynCell);
        cell.removeFromRight (6);

        if (dynLabels[i] != nullptr)
            dynLabels[i]->setBounds (cell.removeFromLeft (juce::jmin (52, cell.getWidth() / 3)));

        if (dynSliders[i] != nullptr)
            dynSliders[i]->setBounds (cell);
    }

    tabs.setBounds (bounds);

    const auto tabContent = juce::Rectangle<int> (0, 0, bounds.getWidth(),
                                                  bounds.getHeight() - tabs.getTabBarDepth());

    // Main: the eight everyday controls, four across.
    auto mainArea = tabContent;
    layoutRow (mainArea.removeFromTop (mainArea.getHeight() / 2), 4, mainKnobs, 0, 4);
    layoutRow (mainArea, 4, mainKnobs, 4, 4);

    // Space: seven columns. The reverb type menu takes the fourth cell of the
    // first row, directly after the three reverb knobs it belongs with.
    auto spaceArea = tabContent;
    auto spaceTop = spaceArea.removeFromTop (spaceArea.getHeight() / 2);
    layoutRow (spaceTop, 7, spaceKnobs, 0, 6, &reverbTypeMenu, 3);
    layoutRow (spaceArea, 7, spaceKnobs, 6, 6);

    reverbTypeLabel.setBounds (reverbTypeMenu.getBounds().withY (reverbTypeMenu.getY() - 15)
                                                         .withHeight (14));

    // Dynamics: five columns, with auto gain in the last cell of row two.
    auto dynamicsArea = tabContent;
    layoutRow (dynamicsArea.removeFromTop (dynamicsArea.getHeight() / 2), 5, dynamicsKnobs, 0, 5);
    layoutRow (dynamicsArea, 5, dynamicsKnobs, 5, 4, &autoGainButton, 4);

    // FX: one row per effect, six columns, so a row is a thing rather than
    // a shelf of unrelated knobs.
    auto fxArea = tabContent;
    const auto fxRowHeight = fxArea.getHeight() / 3;

    layoutRow (fxArea.removeFromTop (fxRowHeight), 7, fxKnobs, 0, 3,
               fxMenus[0].get(), 0, nullptr, -1, fxRowCaptions[0].get());
    layoutRow (fxArea.removeFromTop (fxRowHeight), 7, fxKnobs, 3, 4,
               fxMenus[1].get(), 0, fxMenus[2].get(), 1, fxRowCaptions[1].get());
    layoutRow (fxArea, 7, fxKnobs, 7, 6, nullptr, -1, nullptr, -1, fxRowCaptions[2].get());

    for (size_t i = 0; i < fxMenus.size(); ++i)
        if (fxMenus[i] != nullptr && fxMenuLabels[i] != nullptr)
            fxMenuLabels[i]->setBounds (fxMenus[i]->getBounds()
                                            .withY (fxMenus[i]->getY() - 16).withHeight (15));
}
} // namespace KVL
