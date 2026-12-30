#include "MainWindow.h"

namespace openstudio
{
MainWindow::MainWindow (Session& session)
    : juce::DocumentWindow ("OpenStudio", theme::panel, juce::DocumentWindow::allButtons)
{
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    setUsingNativeTitleBar (true);
    main = new MainComponent (session);
    setContentOwned (main, true);
    setResizable (true, false);
    setResizeLimits (1100, 600, 10000, 10000);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
    main->grabKeyboardFocus();
}

MainWindow::~MainWindow()
{
    clearContentComponent();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
}
}
