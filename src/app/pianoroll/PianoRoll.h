#pragma once

#include "Session.h"
#include "../shell/Theme.h"

namespace openstudio
{
/** Editor de las notas de un clip: teclado a la izquierda y rejilla a la derecha.
    Clic en hueco crea una nota, arrastrar la mueve o alarga, clic derecho la borra. */
class PianoRoll : public juce::Component,
                  private juce::ScrollBar::Listener,
                  private juce::Timer
{
public:
    explicit PianoRoll (Session&);
    ~PianoRoll() override;

    std::function<void()> onClose;

    void open (juce::uint64 clipID);
    juce::uint64 clipID() const          { return id; }
    void refresh();                      // unas 30 veces por segundo
    bool deleteSelected();               // false si no hay ninguna nota elegida

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr int toolbarHeight = 36, rulerHeight = 18, keyWidth = 78, barSize = 12;
    enum class Drag { none, create, move, resize, key };

    juce::Rectangle<int> gridArea() const;
    bool isDrums() const                 { return instrument == InstrumentPlugin::drums; }
    int rowHeight() const                { return isDrums() ? 22 : 14; }
    int numRows() const;
    int pitchForRow (int) const;
    int rowForPitch (int) const;         // -1 si no se ve
    double gridBeats() const;
    double clipBeats() const;
    float xFor (double beat) const;
    double beatFor (float x) const;
    juce::Rectangle<float> boundsFor (const NoteInfo&) const;
    const NoteInfo* noteAt (juce::Point<float>) const;
    const NoteInfo* selectedNote() const;
    void changeLength (int bars);
    void audition (int pitch);
    void stopAudition();
    void layoutScrollBars();
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void timerCallback() override        { stopAudition(); }

    Session& session;
    juce::uint64 id = 0, selected = 0;
    ClipInfo clip;
    int instrument = 0;
    double pixelsPerBeat = 80.0, scrollBeats = 0.0, cursorBeat = -1.0, lastLength = 0.5;
    int scrollY = 0, soundingPitch = -1, soundingTrack = 0;

    Drag drag = Drag::none;
    NoteInfo original, preview;

    juce::Label title, gridLabel, velocityLabel;
    juce::ComboBox grid;
    juce::TextButton shorter, longer, erase, close;
    juce::Slider velocity;
    juce::ScrollBar horizontal { false }, vertical { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
};
}
