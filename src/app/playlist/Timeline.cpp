#include "Timeline.h"

namespace openstudio
{
namespace
{
    bool same (const std::vector<ClipInfo>& a, const std::vector<ClipInfo>& b)
    {
        return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (const ClipInfo& x, const ClipInfo& y)
        {
            return x.id == y.id && x.track == y.track && juce::exactlyEqual (x.start, y.start)
                    && juce::exactlyEqual (x.end, y.end) && juce::exactlyEqual (x.offset, y.offset) && x.file == y.file
                    && std::equal (x.notes.begin(), x.notes.end(), y.notes.begin(), y.notes.end(),
                                   [] (const NoteInfo& a1, const NoteInfo& b1)
                                   {
                                       return a1.pitch == b1.pitch && juce::exactlyEqual (a1.start, b1.start)
                                               && juce::exactlyEqual (a1.length, b1.length);
                                   });
        });
    }
}

Timeline::Timeline (Session& s) : session (s)
{
    formats.registerBasicFormats();
    addAndMakeVisible (headerClip);
    headerClip.setInterceptsMouseClicks (false, true);

    for (auto* bar : { &horizontal, &vertical })
    {
        bar->addListener (this);
        bar->setAutoHide (false);
        addAndMakeVisible (bar);
    }
}

Timeline::~Timeline()
{
    for (auto& t : thumbnails)
        t.second->removeChangeListener (this);
}

juce::Rectangle<int> Timeline::laneArea() const
{
    return getLocalBounds().withTrimmedLeft (headerWidth).withTrimmedTop (rulerHeight)
                           .withTrimmedRight (barSize).withTrimmedBottom (barSize);
}

float Timeline::xFor (double seconds) const    { return (float) (headerWidth + (seconds - scrollSeconds) * pixelsPerSecond); }
double Timeline::secondsFor (float x) const    { return juce::jmax (0.0, scrollSeconds + (x - headerWidth) / pixelsPerSecond); }
int Timeline::trackAt (float y) const          { return (int) std::floor ((y - rulerHeight + scrollY) / rowHeight); }

juce::Rectangle<float> Timeline::boundsFor (const ClipInfo& c) const
{
    return { xFor (c.start), (float) (rulerHeight + c.track * rowHeight - scrollY + 3),
             (float) ((c.end - c.start) * pixelsPerSecond), (float) rowHeight - 6.0f };
}

const ClipInfo* Timeline::clipAt (juce::Point<float> p) const
{
    if (! laneArea().toFloat().contains (p))
        return nullptr;

    for (auto i = clips.rbegin(); i != clips.rend(); ++i)     // el de encima primero
        if (boundsFor (*i).contains (p))
            return &*i;

    return nullptr;
}

double Timeline::snapped (double seconds) const
{
    if (! snap)
        return juce::jmax (0.0, seconds);

    const auto beat = session.beatSeconds();
    return juce::jmax (0.0, std::round (seconds / beat) * beat);
}

juce::AudioThumbnail& Timeline::thumbnailFor (const juce::File& file)
{
    auto& thumbnail = thumbnails[file.getFullPathName()];

    if (thumbnail == nullptr)
    {
        thumbnail = std::make_unique<juce::AudioThumbnail> (256, formats, cache);
        thumbnail->addChangeListener (this);
        thumbnail->setSource (new juce::FileInputSource (file));
    }

    return *thumbnail;
}

void Timeline::rebuildHeaders()
{
    headers.clear();

    for (int i = 0; i < session.numTracks(); ++i)
    {
        auto* header = headers.add (new TrackHeader (session, i));

        // Se aplaza: borrar la pista destruye la cabecera que recibio el clic.
        header->onDelete = [safe = juce::Component::SafePointer<Timeline> (this), i]
        {
            juce::MessageManager::callAsync ([safe, i]
            {
                if (safe != nullptr)
                    safe->session.removeTrack (i);
            });
        };

        headerClip.addAndMakeVisible (header);
    }

    resized();
}

void Timeline::refresh()
{
    if (headers.size() != session.numTracks())
        rebuildHeaders();

    for (auto* h : headers)
        h->refresh();

    auto latest = session.clips();
    const auto now = session.positionSeconds();
    const auto rec = session.isRecording();
    bool dirty = ! same (latest, clips) || rec != recording;
    clips = std::move (latest);
    recording = rec;

    if (std::none_of (clips.begin(), clips.end(), [this] (const ClipInfo& c) { return c.id == selected; }))
        selected = 0;

    if (! juce::exactlyEqual (now, cursor))
    {
        cursor = now;
        dirty = true;

        // La vista sigue al cursor mientras suena.
        if (session.isPlaying() && drag == Drag::none && xFor (cursor) > (float) laneArea().getRight() - 20.0f)
            scrollSeconds = cursor - 40.0 / pixelsPerSecond;
    }

    if (dirty)
    {
        updateScrollBars();
        repaint();
    }
}

void Timeline::updateScrollBars()
{
    const auto visible = laneArea().getWidth() / pixelsPerSecond;

    if (visible <= 0.0)
        return;

    const auto total = juce::jmax (session.lengthSeconds() + visible * 0.5, cursor + visible * 0.5, scrollSeconds + visible);
    horizontal.setRangeLimits (0.0, total, juce::dontSendNotification);
    horizontal.setCurrentRange (scrollSeconds, visible, juce::dontSendNotification);

    const auto height = juce::jmax (1, laneArea().getHeight());
    const auto content = juce::jmax (height, session.numTracks() * rowHeight);
    scrollY = juce::jlimit (0, content - height, scrollY);
    vertical.setRangeLimits (0.0, content, juce::dontSendNotification);
    vertical.setCurrentRange (scrollY, height, juce::dontSendNotification);

    for (int i = 0; i < headers.size(); ++i)
        headers[i]->setBounds (0, i * rowHeight - scrollY, headerWidth, rowHeight);
}

void Timeline::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &horizontal)
        scrollSeconds = start;
    else
        scrollY = (int) start;

    updateScrollBars();
    repaint();
}

void Timeline::zoom (double factor)
{
    pixelsPerSecond = juce::jlimit (5.0, 800.0, pixelsPerSecond * factor);
    updateScrollBars();
    repaint();
}

void Timeline::resized()
{
    const auto lanes = laneArea();
    headerClip.setBounds (0, rulerHeight, headerWidth, lanes.getHeight());
    horizontal.setBounds (lanes.getX(), lanes.getBottom(), lanes.getWidth(), barSize);
    vertical.setBounds (lanes.getRight(), lanes.getY(), barSize, lanes.getHeight());
    updateScrollBars();
}

void Timeline::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    const auto lanes = laneArea();
    const auto beat = session.beatSeconds();

    // Regla y rejilla (compas de 4/4). Si los pulsos quedan muy juntos, solo compases.
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), rulerHeight);
    const bool showBeats = beat * pixelsPerSecond >= 12.0;
    const int labelEvery = juce::jmax (1, (int) std::ceil (44.0 / (beat * 4.0 * pixelsPerSecond)));
    g.setFont (juce::Font (juce::FontOptions (12.0f)));

    for (int i = (int) (scrollSeconds / beat); xFor (i * beat) < (float) lanes.getRight(); ++i)
    {
        const bool bar = i % 4 == 0;
        const auto x = xFor (i * beat);

        if (x < (float) lanes.getX() || (! bar && ! showBeats))
            continue;

        g.setColour (juce::Colours::white.withAlpha (bar ? 0.18f : 0.07f));
        g.drawVerticalLine ((int) x, (float) lanes.getY(), (float) lanes.getBottom());

        if (bar && (i / 4) % labelEvery == 0)
        {
            g.setColour (theme::dimText);
            g.drawText (juce::String (i / 4 + 1), (int) x + 3, 0, 44, rulerHeight, juce::Justification::centredLeft);
        }
    }

    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (lanes);

        for (int i = 0; i < session.numTracks(); ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRect (lanes.getX(), rulerHeight + (i + 1) * rowHeight - scrollY - 1, lanes.getWidth(), 1);
        }

        for (const auto& clip : clips)
        {
            const auto& c = (drag != Drag::none && drag != Drag::seek && clip.id == preview.id) ? preview : clip;
            auto box = boundsFor (c);

            if (! box.intersects (lanes.toFloat()))
                continue;

            g.setColour (theme::clip);
            g.fillRoundedRectangle (box, 4.0f);

            auto wave = box.toNearestInt().reduced (1, 2);
            const auto title = wave.removeFromTop (15);
            g.setColour (juce::Colours::white.withAlpha (0.8f));

            if (c.midi)
            {
                juce::Graphics::ScopedSaveState inside (g);
                g.reduceClipRegion (wave);
                int low = 127, high = 0;

                for (auto& n : c.notes)
                {
                    low = juce::jmin (low, n.pitch);
                    high = juce::jmax (high, n.pitch);
                }

                const auto rows = (float) juce::jmax (12, high - low + 1);

                for (auto& n : c.notes)
                    g.fillRect (box.getX() + (float) (n.start * beat * pixelsPerSecond),
                                (float) wave.getY() + (float) (high - n.pitch) * (float) (wave.getHeight() - 3) / rows,
                                juce::jmax (2.0f, (float) (n.length * beat * pixelsPerSecond) - 1.0f), 3.0f);
            }
            else
            {
                const auto visible = wave.getIntersection (lanes);
                auto& thumbnail = thumbnailFor (c.file);

                if (thumbnail.getTotalLength() > 0.0 && ! visible.isEmpty())
                    thumbnail.drawChannels (g, visible,
                                            c.offset + (visible.getX() - box.getX()) / pixelsPerSecond,
                                            c.offset + (visible.getRight() - box.getX()) / pixelsPerSecond, 1.0f);
            }

            const bool missing = ! c.midi && ! c.file.existsAsFile();
            g.setColour (missing ? theme::danger : juce::Colours::white);
            g.setFont (juce::Font (juce::FontOptions (12.0f)));
            g.drawText (missing ? "Falta: " + c.name : c.name, title.reduced (4, 0), juce::Justification::centredLeft);

            g.setColour (c.id == selected ? theme::accent : juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (box, 4.0f, c.id == selected ? 2.0f : 1.0f);
        }

        if (recording)
        {
            const auto x = xFor (session.recordingStartSeconds());
            const juce::Rectangle<float> box (x, (float) (rulerHeight + session.armedTrack() * rowHeight - scrollY + 3),
                                              juce::jmax (0.0f, xFor (cursor) - x), (float) rowHeight - 6.0f);
            g.setColour (theme::danger.withAlpha (0.45f));
            g.fillRoundedRectangle (box, 4.0f);
        }

        if (clips.empty() && ! recording)
        {
            g.setColour (theme::dimText);
            g.setFont (juce::Font (juce::FontOptions (17.0f)));
            g.drawFittedText (juce::String::fromUTF8 ("Arrastra aquí un archivo de audio, pulsa «Importar audio»\n"
                                                      "o pulsa «Grabar». Para componer, pulsa «+ Instrumento»."),
                              lanes, juce::Justification::centred, 3);
        }
    }

    if (const auto x = xFor (cursor); x >= (float) lanes.getX() && x <= (float) lanes.getRight())
    {
        g.setColour (recording ? theme::danger : theme::accent);
        g.fillRect (x, 0.0f, 2.0f, (float) lanes.getBottom());
    }
}

void Timeline::mouseMove (const juce::MouseEvent& e)
{
    auto pointer = juce::MouseCursor::NormalCursor;

    if (const auto* c = clipAt (e.position))
    {
        const auto box = boundsFor (*c);
        pointer = (e.position.x - box.getX() < 7.0f || box.getRight() - e.position.x < 7.0f)
                      ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor;
    }

    setMouseCursor (pointer);
}

void Timeline::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;

    if (e.position.x < (float) headerWidth || recording)
        return;

    if (const auto* c = clipAt (e.position))
    {
        selected = c->id;
        original = preview = *c;
        const auto box = boundsFor (*c);
        drag = e.position.x - box.getX() < 7.0f     ? Drag::trimStart
             : box.getRight() - e.position.x < 7.0f ? Drag::trimEnd
                                                    : Drag::move;
    }
    else
    {
        selected = 0;
        drag = Drag::seek;
        session.setPositionSeconds (snapped (secondsFor (e.position.x)));
    }

    refresh();
    repaint();
}

void Timeline::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::seek)
    {
        session.setPositionSeconds (snapped (secondsFor (e.position.x)));
        refresh();
        return;
    }

    if (drag == Drag::none || e.getDistanceFromDragStart() < 4)
        return;

    const auto delta = e.getDistanceFromDragStartX() / pixelsPerSecond;
    preview = original;

    if (drag == Drag::move)
    {
        preview.start = snapped (original.start + delta);
        preview.end = preview.start + (original.end - original.start);
        preview.track = juce::jlimit (0, session.numTracks() - 1, trackAt (e.position.y));

        // Las notas solo van a pistas de instrumento y el audio a pistas de audio.
        if ((session.trackInstrument (preview.track) >= 0) != original.midi)
            preview.track = original.track;
    }
    else if (drag == Drag::trimStart)
    {
        preview.start = juce::jlimit (juce::jmax (0.0, original.start - original.offset),
                                      original.end - Session::minClipSeconds, snapped (original.start + delta));
        preview.offset = original.offset + (preview.start - original.start);
    }
    else
    {
        const auto length = original.midi ? 0.0 : thumbnailFor (original.file).getTotalLength();
        preview.end = juce::jmax (preview.start + Session::minClipSeconds, snapped (original.end + delta));

        if (length > 0.0)
            preview.end = juce::jmin (preview.end, preview.start + length - preview.offset);
    }

    repaint();
}

void Timeline::mouseUp (const juce::MouseEvent& e)
{
    // Se aplica al soltar, para que cada arrastre sea un solo paso de "deshacer".
    if (e.getDistanceFromDragStart() >= 4)
    {
        if (drag == Drag::move)
            session.moveClip (preview.id, preview.start, preview.track);
        else if (drag == Drag::trimStart || drag == Drag::trimEnd)
            session.trimClip (preview.id, preview.start, preview.end);
    }

    drag = Drag::none;
    refresh();
    repaint();
}

void Timeline::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (recording || ! laneArea().toFloat().contains (e.position))
        return;

    drag = Drag::none;
    juce::uint64 opened = 0;

    if (const auto* c = clipAt (e.position))
    {
        if (c->midi)
            opened = c->id;
    }
    else if (const auto row = trackAt (e.position.y); row < session.numTracks() && session.trackInstrument (row) >= 0)
    {
        // En un hueco de una pista de instrumento: un clip nuevo de un compas.
        const auto bar = session.beatSeconds() * 4.0;
        opened = session.createMidiClip (row, std::floor (secondsFor (e.position.x) / bar) * bar, bar);
    }

    if (opened != 0)
    {
        selected = opened;
        refresh();

        if (onOpenClip)
            onOpenClip (opened);
    }
}

void Timeline::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto position = e.getEventRelativeTo (this).position;

    if (e.mods.isCommandDown())
    {
        const auto under = secondsFor (position.x);
        zoom (wheel.deltaY > 0 ? 1.25 : 0.8);
        scrollSeconds = juce::jmax (0.0, under - (position.x - headerWidth) / pixelsPerSecond);
    }
    else if (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        const auto amount = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
        scrollSeconds = juce::jmax (0.0, scrollSeconds - amount * 300.0 / pixelsPerSecond);
    }
    else
    {
        scrollY -= (int) (wheel.deltaY * 200.0f);
    }

    updateScrollBars();
    repaint();
}

bool Timeline::canSplit() const
{
    for (const auto& c : clips)
        if (c.id == selected)
            return cursor > c.start + Session::minClipSeconds && cursor < c.end - Session::minClipSeconds;

    return false;
}

void Timeline::splitSelected()        { if (! recording) session.splitClip (selected, session.positionSeconds()); refresh(); }
void Timeline::duplicateSelected()    { if (! recording) session.duplicateClip (selected); refresh(); }
void Timeline::deleteSelected()       { if (! recording) session.deleteClip (selected); refresh(); }

bool Timeline::isInterestedInFileDrag (const juce::StringArray& files)
{
    return ! recording && files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;mp3;flac;ogg;aif;aiff");
}

void Timeline::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (onFileDropped)
        onFileDropped (juce::File (files[0]), juce::jlimit (0, session.numTracks() - 1, trackAt ((float) y)),
                       x > headerWidth ? snapped (secondsFor ((float) x)) : 0.0);
}
}
