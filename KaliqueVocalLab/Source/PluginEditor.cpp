#include "PluginEditor.h"

namespace KVL
{
namespace
{
    const juce::Identifier uiClassic { "uiClassicMode" };
    const juce::Identifier uiDark { "uiDarkMode" };
    const juce::Identifier uiReduceMotion { "uiReduceMotion" };
}

KaliqueVocalLabEditor::KaliqueVocalLabEditor (KaliqueVocalLabProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p)
{
    classicMode = (bool) processor.getUiProperty (uiClassic, false);
    darkMode = (bool) processor.getUiProperty (uiDark, false);
    reduceMotion = (bool) processor.getUiProperty (uiReduceMotion, false);

    applyTheme();
    buildView();

    setResizable (true, true);

    // Minimal Liquid is specified at 1000 x 640 and that is the default.
    // The lower bound is what the layout still reads at rather than a round
    // number: below about 820 the preset bubbles stop fitting beside the
    // orb and the drawer's two columns collapse into one.
    setResizeLimits (820, 580, 1500, 1100);
    setSize (1000, 640);
    heightWithoutDrawer = 640;
}

KaliqueVocalLabEditor::~KaliqueVocalLabEditor() = default;

// ---------------------------------------------------------------------------
void KaliqueVocalLabEditor::applyTheme()
{
    theme = darkMode ? Theme::darkLiquid() : Theme::lightMinimalLiquid();
}

void KaliqueVocalLabEditor::buildView()
{
    liquidView.reset();
    classicView.reset();

    if (classicMode)
    {
        // Classic mode has no drawer, so any room made for one goes back.
        if (drawerExtra > 0)
        {
            setSize (getWidth(), heightWithoutDrawer);
            drawerExtra = 0;
        }

        classicView = std::make_unique<ClassicView> (processor);
        addAndMakeVisible (classicView.get());
    }
    else
    {
        liquidView = std::make_unique<LiquidView> (processor, theme);
        liquidView->setTheme (theme);
        liquidView->setReduceMotion (reduceMotion);
        liquidView->onSettings = [this] { showSettingsMenu(); };

        liquidView->onDrawerHeightChanged = [this] (int extra)
        {
            // The drawer makes the window taller rather than covering the
            // orb. heightWithoutDrawer is remembered so a window the user
            // has resized comes back to their size, not to the default.
            if (extra > 0 && drawerExtra == 0)
                heightWithoutDrawer = getHeight();

            drawerExtra = extra;

            const auto wanted = juce::jlimit (getMinimumHeight(), getMaximumHeight(),
                                              heightWithoutDrawer + extra);
            setSize (getWidth(), wanted);
        };
        addAndMakeVisible (liquidView.get());
    }

    resized();
    repaint();
}

void KaliqueVocalLabEditor::setClassicMode (bool useClassic)
{
    if (useClassic == classicMode)
        return;

    classicMode = useClassic;
    processor.setUiProperty (uiClassic, classicMode);
    buildView();
}

void KaliqueVocalLabEditor::setDarkMode (bool useDark)
{
    darkMode = useDark;
    processor.setUiProperty (uiDark, darkMode);
    applyTheme();

    if (liquidView != nullptr)
        liquidView->setTheme (theme);

    repaint();
}

void KaliqueVocalLabEditor::setReduceMotion (bool shouldReduce)
{
    reduceMotion = shouldReduce;
    processor.setUiProperty (uiReduceMotion, reduceMotion);

    if (liquidView != nullptr)
        liquidView->setReduceMotion (reduceMotion);
}

void KaliqueVocalLabEditor::setDetailsOpen (bool shouldBeOpen)
{
    if (liquidView != nullptr)
        liquidView->setDetailsOpen (shouldBeOpen);
}

int KaliqueVocalLabEditor::getMinimumHeight()
{
    if (auto* constrainer = getConstrainer())
        return constrainer->getMinimumHeight();

    return 580;
}

int KaliqueVocalLabEditor::getMaximumHeight()
{
    if (auto* constrainer = getConstrainer())
        return constrainer->getMaximumHeight();

    return 1100;
}

// ---------------------------------------------------------------------------
void KaliqueVocalLabEditor::showSettingsMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Interface");
    menu.addItem (1, "Dark mode", true, darkMode);
    menu.addItem (2, "Reduce motion", true, reduceMotion);
    menu.addSeparator();
    menu.addItem (3, "Classic mode", true, classicMode);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
        [this] (int result)
        {
            switch (result)
            {
                case 1: setDarkMode (! darkMode); break;
                case 2: setReduceMotion (! reduceMotion); break;
                case 3: setClassicMode (! classicMode); break;
                default: break;
            }
        });
}

// ---------------------------------------------------------------------------
void KaliqueVocalLabEditor::refreshDisplays()
{
    if (classicView != nullptr)
        classicView->refreshDisplays();

    if (liquidView != nullptr)
        liquidView->refreshDisplays();
}

void KaliqueVocalLabEditor::paint (juce::Graphics& g)
{
    // Only ever seen for the instant before a view is built.
    g.fillAll (theme.background);
}

void KaliqueVocalLabEditor::resized()
{
    const auto bounds = getLocalBounds();

    if (classicView != nullptr)
        classicView->setBounds (bounds);

    if (liquidView != nullptr)
        liquidView->setBounds (bounds);
}
} // namespace KVL
