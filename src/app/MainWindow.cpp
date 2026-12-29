#include "MainWindow.h"

namespace openstudio
{
namespace
{
    class InfoPanel : public juce::Component
    {
    public:
        InfoPanel() { setSize (720, 420); }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff1e2127));

            auto area = getLocalBounds().reduced (40);

            g.setColour (juce::Colour (0xffff9f43));
            g.setFont (juce::Font (juce::FontOptions (44.0f, juce::Font::bold)));
            g.drawText ("OpenStudio", area.removeFromTop (64), juce::Justification::centredLeft);

            g.setColour (juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (19.0f)));
            g.drawFittedText (juce::String::fromUTF8 (
                                  "Versión " OPENSTUDIO_VERSION " · Fase 1: base del proyecto\n\n"
                                  "Esta versión solo comprueba que el programa se instala y arranca.\n"
                                  "La interfaz de trabajo y el sonido llegan en la Fase 2."),
                              area, juce::Justification::topLeft, 8);
        }
    };
}

MainWindow::MainWindow()
    : juce::DocumentWindow ("OpenStudio", juce::Colour (0xff1e2127), juce::DocumentWindow::allButtons)
{
    setUsingNativeTitleBar (true);
    setContentOwned (new InfoPanel(), true);
    setResizable (true, false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
}
}
