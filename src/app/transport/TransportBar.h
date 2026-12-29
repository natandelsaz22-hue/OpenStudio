#pragma once

#include "Session.h"
#include "../shell/Theme.h"

namespace openstudio
{
/** Barra superior. Cada control actua directamente sobre la sesion. */
class TransportBar : public juce::Component
{
public:
    explicit TransportBar (Session&);

    std::function<void()> onNew, onOpen, onSave, onAudioSettings, onRecord;

    void togglePlay();
    void refresh();                 // se llama unas 30 veces por segundo
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Meter : public juce::Component
    {
    public:
        void push (float leftDb, float rightDb);
        void paint (juce::Graphics&) override;
    private:
        float level[2] { -100.0f, -100.0f };
    };

    Session& session;
    juce::TextButton newButton, openButton, saveButton, playButton, stopButton, recordButton, metronomeButton, audioButton;
    juce::ToggleButton monitorButton;
    juce::ComboBox inputBox;
    juce::Label inputCaption;
    juce::StringArray inputs;
    int ticks = 0;
    juce::Label time, tempoCaption, tempo, volumeCaption;
    juce::Slider volume;
    Meter meter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
};
}
