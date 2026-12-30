#pragma once

#include "../mixer/Mixer.h"
#include "../pianoroll/PianoRoll.h"
#include "../playlist/Timeline.h"
#include "../transport/TransportBar.h"

namespace openstudio
{
/** Contenido de la ventana: barra, zona de audio y linea de estado.
    Gestiona los dialogos de archivos y avisa antes de perder cambios. */
class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    explicit MainComponent (Session&);

    void open (const juce::File&);
    /** Ejecuta `then` cuando no haya cambios que perder (guardando si el usuario quiere). */
    void confirmDiscard (std::function<void()> then);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

private:
    void timerCallback() override;
    void save (std::function<void()> then = nullptr);
    void chooseProject();
    void chooseAudio();
    void import (const juce::File&, int track, double seconds);
    void toggleRecord();
    void updateEditButtons();
    void showAudioSettings();
    void chooseInstrument();
    void openPianoRoll (juce::uint64 clip);
    void closePianoRoll();
    void showMixer (bool);
    void releaseKeys();
    void report (const juce::Result&);

    Session& session;
    TransportBar bar { session };
    Timeline timeline { session };
    PianoRoll pianoRoll { session };
    Mixer mixer { session };
    juce::TextButton mixerButton;
    juce::TextButton instrumentButton, keysButton;
    std::map<char, std::pair<int, int>> heldKeys;      // tecla -> pista y nota que suena
    int octave = 4;
    juce::TextButton addTrackButton, importButton, splitButton, duplicateButton, deleteButton,
                     undoButton, redoButton, snapButton, zoomOutButton, zoomInButton;
    double lastPosition = 0.0;
    juce::Label status;
    juce::TooltipWindow tooltips { this };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
}
