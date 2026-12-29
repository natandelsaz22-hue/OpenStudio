#pragma once

#include "MainComponent.h"

namespace openstudio
{
class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (Session&);
    void closeButtonPressed() override;
    MainComponent& content()    { return *main; }

private:
    juce::LookAndFeel_V4 look { juce::LookAndFeel_V4::getDarkColourScheme() };
    MainComponent* main = nullptr;               // lo posee DocumentWindow

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)

public:
    ~MainWindow() override;
};
}
