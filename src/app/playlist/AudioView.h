#pragma once

#include "Session.h"
#include "../shell/Theme.h"

namespace openstudio
{
/** Forma de onda del audio importado, con regla de tiempo y cursor.
    Clic para mover el cursor; arrastrar un archivo encima lo importa. */
class AudioView : public juce::Component,
                  public juce::FileDragAndDropTarget,
                  private juce::ChangeListener
{
public:
    explicit AudioView (Session&);
    ~AudioView() override;

    std::function<void()> onChooseFile;
    std::function<void (juce::File)> onFileDropped;

    void refresh();                              // mueve el cursor y detecta cambios de audio
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override    { repaint(); }
    juce::Rectangle<int> waveArea() const;
    double visibleSeconds() const;
    void seek (const juce::MouseEvent&);

    Session& session;
    juce::AudioFormatManager formats;
    juce::AudioThumbnailCache cache { 4 };
    juce::AudioThumbnail thumbnail { 512, formats, cache };
    juce::File shown;
    juce::TextButton importButton;
    double cursor = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioView)
};
}
