#include "AudioView.h"

namespace openstudio
{
AudioView::AudioView (Session& s) : session (s)
{
    formats.registerBasicFormats();
    thumbnail.addChangeListener (this);

    importButton.setButtonText ("Importar audio");
    importButton.setWantsKeyboardFocus (false);
    importButton.onClick = [this] { if (onChooseFile) onChooseFile(); };
    addAndMakeVisible (importButton);
}

AudioView::~AudioView()
{
    thumbnail.removeChangeListener (this);
}

juce::Rectangle<int> AudioView::waveArea() const
{
    return getLocalBounds().reduced (12).withTrimmedTop (44);
}

double AudioView::visibleSeconds() const
{
    return juce::jmax (8.0, session.audioLengthSeconds());
}

void AudioView::refresh()
{
    if (const auto file = session.audioFile(); file != shown)
    {
        shown = file;
        thumbnail.setSource (file.existsAsFile() ? new juce::FileInputSource (file) : nullptr);
        repaint();
    }

    if (const auto now = session.positionSeconds(); ! juce::exactlyEqual (now, cursor))
    {
        cursor = now;
        repaint();
    }
}

void AudioView::resized()
{
    importButton.setBounds (getLocalBounds().reduced (12).removeFromTop (34).removeFromLeft (150));
}

void AudioView::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);

    auto area = waveArea();
    const auto length = visibleSeconds();
    const auto xFor = [&] (double seconds) { return area.getX() + (int) (seconds / length * area.getWidth()); };

    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (juce::FontOptions (16.0f)));
    g.drawText (shown == juce::File() ? juce::String() : shown.getFileName(),
                getLocalBounds().reduced (12).removeFromTop (34).withTrimmedLeft (164),
                juce::Justification::centredLeft);

    // Regla de tiempo
    auto ruler = area.removeFromTop (24);
    g.setColour (theme::panel);
    g.fillRect (ruler);
    const int step = juce::jmax (1, (int) std::ceil (length / 12.0));
    g.setFont (juce::Font (juce::FontOptions (13.0f)));

    for (int t = 0; t < (int) length; t += step)
    {
        g.setColour (theme::dimText);
        g.drawVerticalLine (xFor (t), (float) ruler.getY(), (float) ruler.getBottom());
        g.drawText (juce::String::formatted ("%d:%02d", t / 60, t % 60), xFor (t) + 4, ruler.getY(), 60,
                    ruler.getHeight(), juce::Justification::centredLeft);
    }

    if (shown == juce::File())
    {
        g.setColour (theme::dimText);
        g.setFont (juce::Font (juce::FontOptions (18.0f)));
        g.drawFittedText (juce::String::fromUTF8 ("Arrastra aquí un archivo de audio (WAV, MP3, FLAC...)\no pulsa «Importar audio»"),
                          area, juce::Justification::centred, 2);
    }
    else
    {
        const auto clip = area.withRight (xFor (session.audioLengthSeconds())).reduced (0, 6);
        g.setColour (theme::clip);
        g.fillRect (clip);

        if (thumbnail.getTotalLength() > 0.0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            thumbnail.drawChannels (g, clip.reduced (0, 4), 0.0, thumbnail.getTotalLength(), 1.0f);
        }
        else
        {
            g.setColour (theme::danger);
            g.drawText ("No se encuentra el archivo de audio", clip, juce::Justification::centred);
        }
    }

    g.setColour (theme::accent);
    g.fillRect (juce::jmin (xFor (cursor), area.getRight() - 2), ruler.getY(), 2, ruler.getHeight() + area.getHeight());
}

void AudioView::seek (const juce::MouseEvent& e)
{
    const auto area = waveArea();

    if (area.getWidth() > 0 && area.contains (e.getMouseDownPosition()))
    {
        const auto proportion = juce::jlimit (0.0, 1.0, (e.position.x - (double) area.getX()) / area.getWidth());
        session.setPositionSeconds (proportion * visibleSeconds());
        refresh();
    }
}

void AudioView::mouseDown (const juce::MouseEvent& e)    { seek (e); }
void AudioView::mouseDrag (const juce::MouseEvent& e)    { seek (e); }

bool AudioView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;mp3;flac;ogg;aif;aiff");
}

void AudioView::filesDropped (const juce::StringArray& files, int, int)
{
    if (onFileDropped)
        onFileDropped (juce::File (files[0]));
}
}
