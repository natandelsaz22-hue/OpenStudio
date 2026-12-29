#include "TransportBar.h"

namespace openstudio
{
namespace
{
    juce::String text (const char* utf8)    { return juce::String::fromUTF8 (utf8); }
}

void TransportBar::Meter::push (float leftDb, float rightDb)
{
    // Sube al instante y baja suavemente.
    level[0] = juce::jmax (leftDb,  level[0] - 2.0f);
    level[1] = juce::jmax (rightDb, level[1] - 2.0f);
    repaint();
}

void TransportBar::Meter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();

    for (int c = 0; c < 2; ++c)
    {
        auto bar = area.removeFromTop ((float) getHeight() / 2.0f).reduced (0.0f, 1.0f);
        g.setColour (theme::background);
        g.fillRect (bar);
        g.setColour (level[c] > 0.0f ? theme::danger : theme::good);
        g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, (level[c] + 60.0f) / 60.0f)));
    }
}

TransportBar::TransportBar (Session& s) : session (s)
{
    auto setup = [this] (juce::TextButton& button, const char* label, const char* help, std::function<void()> action)
    {
        button.setButtonText (text (label));
        button.setTooltip (text (help));
        button.onClick = std::move (action);
        button.setWantsKeyboardFocus (false);       // la barra espaciadora queda para reproducir
        addAndMakeVisible (button);
    };

    setup (newButton,  "Nuevo",   "Proyecto nuevo (Ctrl+N)",  [this] { if (onNew)  onNew(); });
    setup (openButton, "Abrir",   "Abrir proyecto (Ctrl+O)",  [this] { if (onOpen) onOpen(); });
    setup (saveButton, "Guardar", "Guardar proyecto (Ctrl+S)", [this] { if (onSave) onSave(); });
    setup (playButton, "Reproducir", "Reproducir o pausar (barra espaciadora)", [this] { togglePlay(); });
    setup (stopButton, "Parar",   "Parar y volver al principio", [this] { session.stop(); refresh(); });
    setup (recordButton, "Grabar", "Grabar en la pista marcada con R (tecla R)", [this] { if (onRecord) onRecord(); });
    recordButton.setColour (juce::TextButton::buttonColourId, theme::danger.darker (0.6f));
    recordButton.setColour (juce::TextButton::buttonOnColourId, theme::danger);

    inputCaption.setText ("Entrada", juce::dontSendNotification);
    inputBox.setTooltip (text ("Micrófono o instrumento que se graba"));
    inputBox.setTextWhenNothingSelected ("Sin entrada");
    inputBox.setTextWhenNoChoicesAvailable ("Sin entrada");
    inputBox.setWantsKeyboardFocus (false);
    inputBox.onChange = [this]
    {
        session.setInput (inputBox.getSelectedItemIndex());
        session.setMonitoring (session.monitoring());
    };

    monitorButton.setButtonText ("Escucharme");
    monitorButton.setTooltip (text ("Oír la entrada mientras grabas. Usa auriculares para evitar acoples."));
    monitorButton.setWantsKeyboardFocus (false);
    monitorButton.onClick = [this] { session.setMonitoring (monitorButton.getToggleState()); };

    for (auto* c : std::initializer_list<juce::Component*> { &inputCaption, &inputBox, &monitorButton })
        addAndMakeVisible (c);

    setup (metronomeButton, "Metrónomo", "Marca el pulso mientras se reproduce",
           [this] { session.setMetronome (metronomeButton.getToggleState()); });
    setup (audioButton, "Audio...", "Elegir tarjeta de sonido y latencia",
           [this] { if (onAudioSettings) onAudioSettings(); });

    metronomeButton.setClickingTogglesState (true);
    metronomeButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
    metronomeButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);

    time.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 24.0f, juce::Font::bold)));
    time.setColour (juce::Label::textColourId, theme::accent);
    time.setColour (juce::Label::backgroundColourId, theme::background);
    time.setJustificationType (juce::Justification::centred);

    tempoCaption.setText ("BPM", juce::dontSendNotification);
    volumeCaption.setText ("Volumen general", juce::dontSendNotification);

    tempo.setEditable (true);
    tempo.setTooltip (text ("Clic para escribir. Afecta al metrónomo, no cambia la velocidad del audio."));
    tempo.setJustificationType (juce::Justification::centred);
    tempo.setColour (juce::Label::backgroundColourId, theme::background);
    tempo.onTextChange = [this]
    {
        const auto value = tempo.getText().replaceCharacter (',', '.').getDoubleValue();

        if (value > 0.0)
            session.setTempo (value);

        tempo.setText (juce::String (session.tempo(), 1), juce::dontSendNotification);
    };

    volume.setSliderStyle (juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (Session::minVolumeDb, Session::maxVolumeDb, 0.1);
    volume.setDoubleClickReturnValue (true, 0.0);
    volume.setPopupDisplayEnabled (true, false, nullptr);
    volume.setTextValueSuffix (" dB");
    volume.setWantsKeyboardFocus (false);
    volume.onValueChange = [this] { session.setVolumeDb ((float) volume.getValue()); };

    for (auto* c : std::initializer_list<juce::Component*> { &time, &tempoCaption, &tempo, &volumeCaption, &volume, &meter })
        addAndMakeVisible (c);

    refresh();
}

void TransportBar::togglePlay()
{
    if (session.isPlaying())
        session.pause();
    else
        session.play();

    refresh();
}

void TransportBar::refresh()
{
    const auto seconds = session.positionSeconds();
    const auto minutes = (int) seconds / 60;
    time.setText (juce::String::formatted ("%02d:%06.3f", minutes, seconds - minutes * 60), juce::dontSendNotification);

    playButton.setButtonText (session.isPlaying() ? "Pausa" : "Reproducir");
    metronomeButton.setToggleState (session.metronome(), juce::dontSendNotification);

    if (! tempo.isBeingEdited())
        tempo.setText (juce::String (session.tempo(), 1), juce::dontSendNotification);

    if (! volume.isMouseButtonDown())
        volume.setValue (session.volumeDb(), juce::dontSendNotification);

    const bool recording = session.isRecording();
    recordButton.setToggleState (recording, juce::dontSendNotification);
    recordButton.setButtonText (recording ? "Grabando" : "Grabar");
    inputBox.setEnabled (! recording);
    monitorButton.setEnabled (! recording);

    // Cada segundo, por si se conecta o desconecta un microfono.
    if (ticks++ % 30 == 0 && ! recording && ! inputBox.isPopupActive())
        if (const auto names = session.inputNames(); names != inputs)
        {
            inputs = names;
            inputBox.clear (juce::dontSendNotification);
            inputBox.addItemList (names, 1);
            inputBox.setSelectedItemIndex (juce::jlimit (0, juce::jmax (0, names.size() - 1), session.input()),
                                           juce::dontSendNotification);
        }

    const auto [left, right] = session.readOutputLevelsDb();
    meter.push (left, right);
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
}

void TransportBar::resized()
{
    auto area = getLocalBounds().reduced (10, 8);
    auto top = area.removeFromTop (34);
    area.removeFromTop (8);
    auto bottom = area;

    for (auto* b : { &newButton, &openButton, &saveButton })
    {
        b->setBounds (top.removeFromLeft (80));
        top.removeFromLeft (6);
    }

    audioButton.setBounds (top.removeFromRight (90));
    top.removeFromLeft (12);
    inputCaption.setBounds (top.removeFromLeft (64));
    inputBox.setBounds (top.removeFromLeft (220));
    top.removeFromLeft (10);
    monitorButton.setBounds (top.removeFromLeft (120));

    playButton.setBounds (bottom.removeFromLeft (110));
    bottom.removeFromLeft (6);
    stopButton.setBounds (bottom.removeFromLeft (70));
    bottom.removeFromLeft (6);
    recordButton.setBounds (bottom.removeFromLeft (90));
    bottom.removeFromLeft (12);
    time.setBounds (bottom.removeFromLeft (150));
    bottom.removeFromLeft (12);
    tempoCaption.setBounds (bottom.removeFromLeft (44));
    tempo.setBounds (bottom.removeFromLeft (64));
    bottom.removeFromLeft (10);
    metronomeButton.setBounds (bottom.removeFromLeft (100));

    auto volumeArea = bottom.removeFromRight (juce::jmin (280, bottom.getWidth()));
    volumeArea.removeFromLeft (8);
    volumeCaption.setBounds (top.removeFromRight (volumeArea.getWidth() + 10).removeFromLeft (130));
    meter.setBounds (volumeArea.removeFromRight (100).reduced (4, 8));
    volume.setBounds (volumeArea);
}
}
