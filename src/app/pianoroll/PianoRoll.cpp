#include "PianoRoll.h"

namespace openstudio
{
namespace
{
    juce::String text (const char* utf8)    { return juce::String::fromUTF8 (utf8); }

    bool isBlackKey (int pitch)             { return juce::MidiMessage::isMidiNoteBlack (pitch); }
    constexpr int highest = 96, lowest = 24;
}

PianoRoll::PianoRoll (Session& s) : session (s)
{
    auto button = [this] (juce::TextButton& b, const char* label, const char* help, std::function<void()> action)
    {
        b.setButtonText (text (label));
        b.setTooltip (text (help));
        b.onClick = std::move (action);
        b.setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    };

    button (shorter, "- Compás", "Acorta el clip un compás", [this] { changeLength (-1); });
    button (longer, "+ Compás", "Alarga el clip un compás", [this] { changeLength (1); });
    button (erase, "Borrar nota", "Supr, o clic derecho sobre la nota", [this] { deleteSelected(); });
    button (close, "Cerrar", "Cierra el editor de notas", [this] { if (onClose) onClose(); });

    for (auto* l : { &title, &gridLabel, &velocityLabel })
        addAndMakeVisible (l);

    gridLabel.setText (text ("Rejilla"), juce::dontSendNotification);
    velocityLabel.setText ("Fuerza", juce::dontSendNotification);

    grid.addItem ("1/4", 1);
    grid.addItem ("1/8", 2);
    grid.addItem ("1/16", 4);
    grid.setSelectedId (4, juce::dontSendNotification);
    grid.setWantsKeyboardFocus (false);
    grid.onChange = [this] { repaint(); };
    addAndMakeVisible (grid);

    velocity.setSliderStyle (juce::Slider::LinearHorizontal);
    velocity.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    velocity.setRange (1, 127, 1);
    velocity.setValue (100, juce::dontSendNotification);
    velocity.setPopupDisplayEnabled (true, false, nullptr);
    velocity.setWantsKeyboardFocus (false);
    // Se aplica al soltar, para que sea un solo paso de "deshacer".
    velocity.onDragEnd = [this]
    {
        if (auto* n = selectedNote())
            session.changeNote (id, n->id, n->pitch, n->start, n->length, (int) velocity.getValue());

        refresh();
    };
    addAndMakeVisible (velocity);

    for (auto* bar : { &horizontal, &vertical })
    {
        bar->addListener (this);
        bar->setAutoHide (false);
        addAndMakeVisible (bar);
    }
}

PianoRoll::~PianoRoll()    { stopAudition(); }

void PianoRoll::open (juce::uint64 clipToEdit)
{
    stopAudition();
    id = clipToEdit;
    selected = 0;
    drag = Drag::none;
    scrollBeats = 0.0;
    refresh();

    // Se empieza donde estan las notas (o en el Do central).
    int centre = 64;

    if (! clip.notes.empty())
    {
        int total = 0;
        for (auto& n : clip.notes)
            total += n.pitch;
        centre = total / (int) clip.notes.size();
    }

    scrollY = isDrums() ? 0 : (highest - centre) * rowHeight() - gridArea().getHeight() / 2;
    pixelsPerBeat = juce::jlimit (30.0, 200.0, gridArea().getWidth() / juce::jmax (4.0, clipBeats()));
    layoutScrollBars();
    repaint();
}

void PianoRoll::refresh()
{
    if (id == 0)
        return;

    bool found = false;

    for (auto& c : session.clips())
        if (c.id == id && c.midi)
        {
            clip = c;
            found = true;
        }

    if (! found)
    {
        if (onClose)
            onClose();

        return;
    }

    instrument = session.trackInstrument (clip.track);
    cursorBeat = (session.positionSeconds() - clip.start) / session.beatSeconds();
    title.setText ("Notas: " + session.trackName (clip.track), juce::dontSendNotification);

    if (selectedNote() == nullptr)
        selected = 0;

    erase.setEnabled (selected != 0);

    if (auto* n = selectedNote(); n != nullptr && ! velocity.isMouseButtonDown())
        velocity.setValue (n->velocity, juce::dontSendNotification);

    layoutScrollBars();
    repaint();
}

juce::Rectangle<int> PianoRoll::gridArea() const
{
    return getLocalBounds().withTrimmedTop (toolbarHeight + rulerHeight).withTrimmedLeft (keyWidth)
                           .withTrimmedRight (barSize).withTrimmedBottom (barSize);
}

int PianoRoll::numRows() const
{
    return isDrums() ? (int) InstrumentPlugin::drumNotes().size() : highest - lowest + 1;
}

int PianoRoll::pitchForRow (int row) const
{
    if (isDrums())
        return InstrumentPlugin::drumNotes()[(size_t) juce::jlimit (0, numRows() - 1, row)].first;

    return juce::jlimit (lowest, highest, highest - row);
}

int PianoRoll::rowForPitch (int pitch) const
{
    for (int row = 0; row < numRows(); ++row)
        if (pitchForRow (row) == pitch)
            return row;

    return -1;
}

double PianoRoll::gridBeats() const    { return 1.0 / juce::jmax (1, grid.getSelectedId()); }
double PianoRoll::clipBeats() const    { return (clip.end - clip.start) / session.beatSeconds(); }
float PianoRoll::xFor (double beat) const    { return (float) (gridArea().getX() + (beat - scrollBeats) * pixelsPerBeat); }
double PianoRoll::beatFor (float x) const    { return juce::jmax (0.0, scrollBeats + (x - gridArea().getX()) / pixelsPerBeat); }

juce::Rectangle<float> PianoRoll::boundsFor (const NoteInfo& n) const
{
    const auto row = rowForPitch (n.pitch);

    if (row < 0)
        return {};

    return { xFor (n.start), (float) (gridArea().getY() + row * rowHeight() - scrollY + 1),
             juce::jmax (4.0f, (float) (n.length * pixelsPerBeat) - 1.0f), (float) rowHeight() - 2.0f };
}

const NoteInfo* PianoRoll::noteAt (juce::Point<float> p) const
{
    for (auto i = clip.notes.rbegin(); i != clip.notes.rend(); ++i)
        if (boundsFor (*i).contains (p))
            return &*i;

    return nullptr;
}

const NoteInfo* PianoRoll::selectedNote() const
{
    for (auto& n : clip.notes)
        if (n.id == selected)
            return &n;

    return nullptr;
}

bool PianoRoll::deleteSelected()
{
    if (selected == 0 || session.isRecording())
        return false;

    session.removeNote (id, selected);
    selected = 0;
    refresh();
    return true;
}

void PianoRoll::changeLength (int bars)
{
    const auto bar = session.beatSeconds() * 4.0;
    session.trimClip (id, clip.start, juce::jmax (clip.start + bar, clip.end + bars * bar));
    refresh();
}

void PianoRoll::audition (int pitch)
{
    stopAudition();
    soundingTrack = clip.track;
    soundingPitch = pitch;
    session.playNote (soundingTrack, pitch, (int) velocity.getValue());
    startTimer (300);
}

void PianoRoll::stopAudition()
{
    stopTimer();

    if (soundingPitch >= 0)
        session.releaseNote (soundingTrack, std::exchange (soundingPitch, -1));
}

void PianoRoll::layoutScrollBars()
{
    const auto area = gridArea();

    if (area.getWidth() <= 0 || area.getHeight() <= 0)
        return;

    const auto visible = area.getWidth() / pixelsPerBeat;
    const auto total = juce::jmax (visible, clipBeats() + 1.0);
    scrollBeats = juce::jlimit (0.0, total - visible, scrollBeats);
    horizontal.setRangeLimits (0.0, total, juce::dontSendNotification);
    horizontal.setCurrentRange (scrollBeats, visible, juce::dontSendNotification);

    const auto content = juce::jmax (area.getHeight(), numRows() * rowHeight());
    scrollY = juce::jlimit (0, content - area.getHeight(), scrollY);
    vertical.setRangeLimits (0.0, content, juce::dontSendNotification);
    vertical.setCurrentRange (scrollY, area.getHeight(), juce::dontSendNotification);
}

void PianoRoll::scrollBarMoved (juce::ScrollBar* bar, double start)
{
    if (bar == &horizontal)
        scrollBeats = start;
    else
        scrollY = (int) start;

    repaint();
}

void PianoRoll::resized()
{
    auto tools = getLocalBounds().removeFromTop (toolbarHeight).reduced (10, 5);
    close.setBounds (tools.removeFromRight (80));
    title.setBounds (tools.removeFromLeft (230));
    gridLabel.setBounds (tools.removeFromLeft (58));
    grid.setBounds (tools.removeFromLeft (76));
    tools.removeFromLeft (14);
    shorter.setBounds (tools.removeFromLeft (84));
    tools.removeFromLeft (4);
    longer.setBounds (tools.removeFromLeft (84));
    tools.removeFromLeft (14);
    erase.setBounds (tools.removeFromLeft (96));
    tools.removeFromLeft (14);
    velocityLabel.setBounds (tools.removeFromLeft (56));
    velocity.setBounds (tools.removeFromLeft (110));

    const auto area = gridArea();
    horizontal.setBounds (area.getX(), area.getBottom(), area.getWidth(), barSize);
    vertical.setBounds (area.getRight(), area.getY(), barSize, area.getHeight());
    layoutScrollBars();
}

void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), toolbarHeight + rulerHeight);
    g.setColour (theme::accent);
    g.fillRect (0, 0, getWidth(), 2);

    const auto area = gridArea();
    const auto length = clipBeats();
    g.setFont (juce::Font (juce::FontOptions (11.0f)));

    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area.withLeft (0));

        for (int row = 0; row < numRows(); ++row)
        {
            const auto y = area.getY() + row * rowHeight() - scrollY;

            if (y + rowHeight() < area.getY() || y > area.getBottom())
                continue;

            const auto pitch = pitchForRow (row);
            const bool black = ! isDrums() && isBlackKey (pitch);

            // Fondo de la fila y tecla.
            g.setColour (black ? juce::Colours::black.withAlpha (0.25f) : juce::Colours::white.withAlpha (0.02f));
            g.fillRect (area.getX(), y, area.getWidth(), rowHeight());
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillRect (area.getX(), y + rowHeight() - 1, area.getWidth(), 1);

            g.setColour (pitch == soundingPitch ? theme::accent
                                                : isDrums() ? theme::panel
                                                            : black ? juce::Colour (0xff20232a) : juce::Colour (0xffe8eaee));
            g.fillRect (0, y, keyWidth - 2, rowHeight() - 1);

            if (isDrums())
            {
                g.setColour (juce::Colours::white);
                g.drawText (text (InstrumentPlugin::drumNotes()[(size_t) row].second), 6, y, keyWidth - 8, rowHeight(),
                            juce::Justification::centredLeft);
            }
            else if (pitch % 12 == 0)
            {
                g.setColour (juce::Colours::black);
                g.drawText ("Do " + juce::String (pitch / 12 - 1), 0, y, keyWidth - 6, rowHeight(), juce::Justification::centredRight);
            }
        }
    }

    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area.withTop (toolbarHeight));
        const auto step = gridBeats();

        for (int i = (int) (scrollBeats / step); xFor (i * step) < (float) area.getRight(); ++i)
        {
            const auto beat = i * step;
            const bool bar = std::abs (std::fmod (beat, 4.0)) < 0.001;
            const bool whole = std::abs (beat - std::round (beat)) < 0.001;
            g.setColour (juce::Colours::white.withAlpha (bar ? 0.3f : whole ? 0.14f : 0.05f));
            g.fillRect (xFor (beat), (float) area.getY(), 1.0f, (float) area.getHeight());

            if (whole)
            {
                g.setColour (theme::dimText);
                g.drawText (juce::String ((int) beat / 4 + 1) + "." + juce::String ((int) beat % 4 + 1),
                            (int) xFor (beat) + 3, toolbarHeight, 36, rulerHeight, juce::Justification::centredLeft);
            }
        }
    }

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (area);

    auto draw = [&] (const NoteInfo& n)
    {
        const auto box = boundsFor (n);
        g.setColour (theme::accent.withAlpha (0.45f + 0.55f * (float) n.velocity / 127.0f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (n.id == selected ? juce::Colours::white : juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (box, 3.0f, n.id == selected ? 2.0f : 1.0f);
    };

    for (auto& n : clip.notes)
        if (! (drag == Drag::move || drag == Drag::resize) || n.id != preview.id)
            draw (n);

    if (drag == Drag::create || drag == Drag::move || drag == Drag::resize)
        draw (preview);

    // Lo que queda fuera del clip no suena.
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmax ((float) area.getX(), xFor (length)), (float) area.getY(),
                                                            (float) area.getRight(), (float) area.getBottom()));

    if (cursorBeat >= 0.0 && cursorBeat <= length)
    {
        g.setColour (theme::accent);
        g.fillRect (xFor (cursorBeat), (float) area.getY(), 2.0f, (float) area.getHeight());
    }
}

void PianoRoll::mouseMove (const juce::MouseEvent& e)
{
    auto pointer = juce::MouseCursor::NormalCursor;

    if (const auto* n = noteAt (e.position))
        pointer = boundsFor (*n).getRight() - e.position.x < 6.0f ? juce::MouseCursor::LeftRightResizeCursor
                                                                   : juce::MouseCursor::DraggingHandCursor;

    setMouseCursor (pointer);
}

void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    const auto area = gridArea();
    const auto row = (int) std::floor ((e.position.y - (float) area.getY() + (float) scrollY) / (float) rowHeight());

    if (e.y < area.getY() || e.y >= area.getBottom() || row < 0 || row >= numRows())
        return;

    if (e.x < keyWidth)
    {
        drag = Drag::key;
        audition (pitchForRow (row));
        repaint();
        return;
    }

    if (e.x >= area.getRight() || session.isRecording())
        return;

    if (const auto* n = noteAt (e.position))
    {
        selected = n->id;

        if (e.mods.isPopupMenu())
        {
            deleteSelected();
            return;
        }

        original = preview = *n;
        drag = boundsFor (*n).getRight() - e.position.x < 6.0f ? Drag::resize : Drag::move;
        audition (n->pitch);
    }
    else if (! e.mods.isPopupMenu() && beatFor (e.position.x) < clipBeats())
    {
        const auto step = gridBeats();
        preview = { 0, pitchForRow (row), std::floor (beatFor (e.position.x) / step) * step, lastLength,
                    (int) velocity.getValue() };
        selected = 0;
        drag = Drag::create;
        audition (preview.pitch);
    }
    else
    {
        selected = 0;
    }

    refresh();
}

void PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none || drag == Drag::key || e.getDistanceFromDragStart() < 4)
        return;

    const auto step = gridBeats();
    const auto snap = [step] (double beats) { return std::round (beats / step) * step; };
    const auto delta = e.getDistanceFromDragStartX() / pixelsPerBeat;

    if (drag == Drag::create)
    {
        preview.length = juce::jmax (step, std::ceil ((beatFor (e.position.x) - preview.start) / step) * step);
    }
    else if (drag == Drag::resize)
    {
        preview.length = juce::jmax (step, snap (original.start + original.length + delta) - original.start);
    }
    else
    {
        preview.start = juce::jlimit (0.0, juce::jmax (0.0, clipBeats() - step), original.start + snap (delta));
        const auto row = (int) std::floor ((e.position.y - (float) gridArea().getY() + (float) scrollY) / (float) rowHeight());
        const auto pitch = pitchForRow (juce::jlimit (0, numRows() - 1, row));

        if (pitch != preview.pitch)
        {
            preview.pitch = pitch;
            audition (pitch);
        }
    }

    repaint();
}

void PianoRoll::mouseUp (const juce::MouseEvent& e)
{
    const auto finished = std::exchange (drag, Drag::none);

    if (finished == Drag::create)
    {
        session.addNote (id, preview.pitch, preview.start, preview.length, preview.velocity);
        lastLength = preview.length;
        refresh();

        // La nota recien puesta queda elegida.
        for (auto& n : clip.notes)
            if (n.pitch == preview.pitch && std::abs (n.start - preview.start) < 0.001)
                selected = n.id;
    }
    else if ((finished == Drag::move || finished == Drag::resize) && e.getDistanceFromDragStart() >= 4)
    {
        session.changeNote (id, preview.id, preview.pitch, preview.start, preview.length, preview.velocity);

        if (finished == Drag::resize)
            lastLength = preview.length;
    }

    refresh();
}

void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCommandDown())
        pixelsPerBeat = juce::jlimit (20.0, 400.0, pixelsPerBeat * (wheel.deltaY > 0 ? 1.25 : 0.8));
    else if (e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
        scrollBeats -= (std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY) * 300.0 / pixelsPerBeat;
    else
        scrollY -= (int) (wheel.deltaY * 150.0f);

    layoutScrollBars();
    repaint();
}
}
