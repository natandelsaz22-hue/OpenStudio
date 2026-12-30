#pragma once

#include "TrackHeader.h"

namespace openstudio
{
/** Linea de tiempo: pistas, clips arrastrables y cursor. */
class Timeline : public juce::Component,
                 public juce::FileDragAndDropTarget,
                 private juce::ScrollBar::Listener,
                 private juce::ChangeListener
{
public:
    explicit Timeline (Session&);
    ~Timeline() override;

    std::function<void (juce::File, int track, double seconds)> onFileDropped;
    std::function<void (juce::uint64 clip)> onOpenClip;       // doble clic en un clip de notas

    void refresh();                              // unas 30 veces por segundo
    void zoom (double factor);
    void setSnap (bool on)                       { snap = on; }
    juce::uint64 selectedClip() const            { return selected; }
    bool canSplit() const;                       // hay clip elegido bajo el cursor
    void splitSelected();
    void duplicateSelected();
    void deleteSelected();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    static constexpr int headerWidth = 232, rulerHeight = 26, rowHeight = 84, barSize = 12;
    enum class Drag { none, seek, move, trimStart, trimEnd };

    juce::Rectangle<int> laneArea() const;       // zona de clips
    float xFor (double seconds) const;
    double secondsFor (float x) const;
    int trackAt (float y) const;
    juce::Rectangle<float> boundsFor (const ClipInfo&) const;
    const ClipInfo* clipAt (juce::Point<float>) const;
    double snapped (double seconds) const;
    juce::AudioThumbnail& thumbnailFor (const juce::File&);
    void updateScrollBars();
    void rebuildHeaders();
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override    { repaint(); }

    Session& session;
    juce::AudioFormatManager formats;
    juce::AudioThumbnailCache cache { 32 };
    std::map<juce::String, std::unique_ptr<juce::AudioThumbnail>> thumbnails;
    juce::Component headerClip;                  // recorta las cabeceras al desplazarse
    juce::OwnedArray<TrackHeader> headers;
    juce::ScrollBar horizontal { false }, vertical { true };
    std::vector<ClipInfo> clips;

    double pixelsPerSecond = 70.0, scrollSeconds = 0.0, cursor = 0.0;
    int scrollY = 0;
    bool snap = true, recording = false;
    juce::uint64 selected = 0;

    Drag drag = Drag::none;
    ClipInfo original, preview;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Timeline)
};
}
