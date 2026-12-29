#pragma once

#include "EngineHost.h"

namespace openstudio
{
/** Ventana principal. En la Fase 1 solo informa; no hay controles sin funcion. */
class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow();
    void closeButtonPressed() override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};
}
