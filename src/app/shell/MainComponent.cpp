#include "MainComponent.h"

namespace openstudio
{
namespace
{
    juce::String text (const char* utf8)    { return juce::String::fromUTF8 (utf8); }

    juce::File documents()    { return juce::File::getSpecialLocation (juce::File::userMusicDirectory); }

    // Fila de letras del teclado del ordenador como teclas de piano, desde Do.
    const juce::String pianoKeys ("AWSEDFTGYHUJK");
}

MainComponent::MainComponent (Session& s) : session (s)
{
    bar.onRecord = [this] { toggleRecord(); };
    bar.onNew  = [this] { confirmDiscard ([this] { session.newProject(); }); };
    bar.onOpen = [this] { confirmDiscard ([this] { chooseProject(); }); };
    bar.onSave = [this] { save(); };
    bar.onAudioSettings = [this] { showAudioSettings(); };
    timeline.onFileDropped = [this] (juce::File f, int track, double seconds) { import (f, track, seconds); };

    timeline.onOpenClip = [this] (juce::uint64 clip) { openPianoRoll (clip); };
    pianoRoll.onClose = [this] { closePianoRoll(); };
    mixer.onClose = [this] { showMixer (false); };

    auto setup = [this] (juce::TextButton& button, const char* label, const char* help, std::function<void()> action)
    {
        button.setButtonText (text (label));
        button.setTooltip (text (help));
        button.onClick = std::move (action);
        button.setWantsKeyboardFocus (false);
        addAndMakeVisible (button);
    };

    setup (addTrackButton, "+ Pista", "Añadir una pista de audio", [this] { session.addTrack(); });
    setup (instrumentButton, "+ Instrumento", "Añadir una pista con un instrumento virtual", [this] { chooseInstrument(); });
    setup (keysButton, "Teclado", "Tocar con el ordenador: A W S E D F T G Y H U J K; Z y X cambian de octava",
           [this] { releaseKeys(); });
    keysButton.setClickingTogglesState (true);
    keysButton.setColour (juce::TextButton::buttonOnColourId, theme::good);
    keysButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setup (importButton, "Importar audio", "Añade un audio en la pista marcada con R, donde está el cursor",
           [this] { chooseAudio(); });
    setup (splitButton, "Dividir", "Corta el clip elegido por el cursor (tecla S)", [this] { timeline.splitSelected(); });
    setup (duplicateButton, "Duplicar", "Repite el clip elegido a continuación (Ctrl+D)", [this] { timeline.duplicateSelected(); });
    setup (deleteButton, "Borrar", "Borra el clip elegido (Supr)", [this] { timeline.deleteSelected(); });
    setup (undoButton, "Deshacer", "Ctrl+Z", [this] { session.undo(); });
    setup (redoButton, "Rehacer", "Ctrl+Y", [this] { session.redo(); });
    setup (snapButton, "Ajustar al pulso", "Los clips y el cursor se pegan a la rejilla del tempo",
           [this] { timeline.setSnap (snapButton.getToggleState()); });
    setup (zoomOutButton, "-", "Alejar (Ctrl + rueda)", [this] { timeline.zoom (0.7); });
    setup (zoomInButton, "+", "Acercar (Ctrl + rueda)", [this] { timeline.zoom (1.4); });
    setup (mixerButton, "Mezclador", "Volumen, panorama y efectos de cada pista (tecla M)",
           [this] { showMixer (mixerButton.getToggleState()); });
    mixerButton.setClickingTogglesState (true);
    mixerButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
    mixerButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    snapButton.setClickingTogglesState (true);
    snapButton.setToggleState (true, juce::dontSendNotification);
    snapButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
    snapButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);

    status.setColour (juce::Label::textColourId, theme::dimText);

    addAndMakeVisible (bar);
    addAndMakeVisible (timeline);
    addAndMakeVisible (status);
    addChildComponent (pianoRoll);
    addChildComponent (mixer);

    setWantsKeyboardFocus (true);
    setSize (1180, 680);
    startTimerHz (30);
    timerCallback();
}

void MainComponent::timerCallback()
{
    // Al llegar al final se para solo, salvo grabando o con el metronomo.
    const auto length = session.lengthSeconds();
    const auto position = session.positionSeconds();

    if (session.isPlaying() && ! session.isRecording() && ! session.metronome()
         && length > 0.0 && lastPosition < length && position >= length)
        session.stop();

    lastPosition = session.positionSeconds();

    bar.refresh();
    timeline.refresh();

    if (pianoRoll.isVisible())
        pianoRoll.refresh();

    if (mixer.isVisible())
        mixer.refresh();

    session.connectMidiKeyboards();
    updateEditButtons();

    auto& devices = session.engine().getDeviceManager().deviceManager;

    if (auto* device = devices.getCurrentAudioDevice())
        status.setText ("Salida: " + device->getName() + "  (" + device->getTypeName() + ", "
                            + juce::String (device->getCurrentSampleRate(), 0) + " Hz)",
                        juce::dontSendNotification);
    else
        status.setText (text ("Sin salida de audio: pulsa «Audio...» y elige un dispositivo"), juce::dontSendNotification);

    if (auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent()))
    {
        const auto name = session.projectFile() == juce::File() ? juce::String (text ("Sin título"))
                                                                 : session.projectFile().getFileNameWithoutExtension();
        const auto title = name + (session.hasUnsavedChanges() ? " *" : "") + " - OpenStudio";

        if (window->getName() != title)
            window->setName (title);
    }
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
}

void MainComponent::resized()
{
    auto area = getLocalBounds();
    bar.setBounds (area.removeFromTop (92));
    status.setBounds (area.removeFromBottom (26).reduced (8, 0));
    auto tools = area.removeFromTop (38).reduced (10, 4);
    auto place = [&tools] (juce::TextButton& b, int width, int gap = 6)
    {
        b.setBounds (tools.removeFromLeft (width));
        tools.removeFromLeft (gap);
    };

    place (addTrackButton, 70);
    place (instrumentButton, 112);
    place (importButton, 115, 14);
    place (splitButton, 66, 4);
    place (duplicateButton, 76, 4);
    place (deleteButton, 62, 14);
    place (undoButton, 78, 4);
    place (redoButton, 72, 14);
    place (mixerButton, 96);
    zoomInButton.setBounds (tools.removeFromRight (28));
    tools.removeFromRight (3);
    zoomOutButton.setBounds (tools.removeFromRight (28));
    tools.removeFromRight (8);
    snapButton.setBounds (tools.removeFromRight (118));
    tools.removeFromRight (6);
    keysButton.setBounds (tools.removeFromRight (76));

    if (pianoRoll.isVisible())
        pianoRoll.setBounds (area.removeFromBottom (juce::jmin (330, area.getHeight() * 6 / 10)));

    if (mixer.isVisible())
        mixer.setBounds (area.removeFromBottom (juce::jmin (360, area.getHeight() * 7 / 10)));

    timeline.setBounds (area);
}

void MainComponent::chooseInstrument()
{
    juce::PopupMenu menu;
    const auto names = InstrumentPlugin::names();

    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i]);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (instrumentButton),
                        [safe = juce::Component::SafePointer<MainComponent> (this)] (int chosen)
                        {
                            if (safe != nullptr && chosen > 0)
                                safe->session.addInstrumentTrack ((InstrumentPlugin::Kind) (chosen - 1));
                        });
}

void MainComponent::showMixer (bool show)
{
    // El mezclador y el editor de notas comparten la parte de abajo.
    if (show)
        pianoRoll.setVisible (false);

    mixer.setVisible (show);
    mixerButton.setToggleState (show, juce::dontSendNotification);
    resized();

    if (show)
        mixer.refresh();
}

void MainComponent::openPianoRoll (juce::uint64 clip)
{
    showMixer (false);
    pianoRoll.setVisible (true);
    resized();
    pianoRoll.open (clip);
}

void MainComponent::closePianoRoll()
{
    pianoRoll.setVisible (false);
    resized();
}

void MainComponent::releaseKeys()
{
    for (auto& [key, sounding] : heldKeys)
        session.releaseNote (sounding.first, sounding.second);

    heldKeys.clear();
}

bool MainComponent::keyStateChanged (bool)
{
    if (! keysButton.getToggleState())
        return false;

    const auto modifiers = juce::ModifierKeys::getCurrentModifiers();
    const auto track = session.armedTrack();
    const bool drums = session.trackInstrument (track) == InstrumentPlugin::drums;
    bool used = false;

    for (int i = 0; i < pianoKeys.length(); ++i)
    {
        const auto key = (char) pianoKeys[i];
        const bool down = juce::KeyPress::isKeyCurrentlyDown (key) && ! modifiers.isCommandDown();
        const bool sounding = heldKeys.count (key) > 0;

        if (down && ! sounding)
        {
            // En la bateria, las teclas recorren los golpes del bombo al platillo.
            const auto& kit = InstrumentPlugin::drumNotes();

            if (drums && i >= (int) kit.size())
                continue;

            const auto pitch = drums ? kit[kit.size() - 1 - (size_t) i].first : 12 * (octave + 1) + i;
            session.playNote (track, pitch);
            heldKeys[key] = { track, pitch };
            used = true;
        }
        else if (! down && sounding)
        {
            session.releaseNote (heldKeys[key].first, heldKeys[key].second);
            heldKeys.erase (key);
            used = true;
        }
    }

    return used;
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    // Con el teclado musical activado, sus letras tocan notas en vez de ser atajos.
    if (keysButton.getToggleState() && ! key.getModifiers().isCommandDown())
    {
        const auto letter = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

        if (letter == 'Z' || letter == 'X')
        {
            releaseKeys();
            octave = juce::jlimit (1, 7, octave + (letter == 'X' ? 1 : -1));
            return true;
        }

        if (pianoKeys.containsChar (letter))
            return true;
    }

    if (key == juce::KeyPress::spaceKey)                                      { bar.togglePlay(); return true; }
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0))  { bar.onSave();     return true; }
    if (key == juce::KeyPress ('o', juce::ModifierKeys::commandModifier, 0))  { bar.onOpen();     return true; }
    if (key == juce::KeyPress ('n', juce::ModifierKeys::commandModifier, 0))  { bar.onNew();      return true; }

    const auto command = juce::ModifierKeys::commandModifier;

    if (key == juce::KeyPress ('m', 0, 0))                                                      { showMixer (! mixer.isVisible()); return true; }
    if (key == juce::KeyPress ('r', 0, 0))                                                      { toggleRecord(); return true; }
    if (key == juce::KeyPress ('s', 0, 0))                                                      { timeline.splitSelected(); return true; }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        // Con el editor de notas abierto, primero se borra la nota elegida.
        if (! (pianoRoll.isVisible() && pianoRoll.deleteSelected()))
            timeline.deleteSelected();

        return true;
    }
    if (key == juce::KeyPress ('d', command, 0))                                                { timeline.duplicateSelected(); return true; }
    if (key == juce::KeyPress ('z', command, 0))                                                { session.undo(); return true; }
    if (key == juce::KeyPress ('y', command, 0)
         || key == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0))        { session.redo(); return true; }

    return false;
}

void MainComponent::report (const juce::Result& result)
{
    if (result.failed())
        juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon,
                                                                              "OpenStudio", result.getErrorMessage()),
                                      nullptr);
}

void MainComponent::open (const juce::File& file)
{
    report (session.openProject (file));
}

void MainComponent::import (const juce::File& file, int track, double seconds)
{
    report (session.importAudio (file, track, seconds));
}

void MainComponent::updateEditButtons()
{
    const bool recording = session.isRecording();
    const bool selected = timeline.selectedClip() != 0 && ! recording;

    splitButton.setEnabled (selected && timeline.canSplit());
    duplicateButton.setEnabled (selected);
    deleteButton.setEnabled (selected);

    for (auto* b : { &addTrackButton, &instrumentButton, &importButton, &undoButton, &redoButton })
        b->setEnabled (! recording);
}

void MainComponent::toggleRecord()
{
    if (session.isRecording() || session.isStartingRecording())
        return session.pause();

    auto start = [safe = juce::Component::SafePointer<MainComponent> (this)]
    {
        if (safe != nullptr)
            safe->session.startRecording ([safe] (juce::Result result)
            {
                if (safe != nullptr)
                    safe->report (result);
            });
    };

    // Grabar notas no crea archivos, asi que no hace falta haber guardado.
    if (session.projectFile() != juce::File() || session.trackInstrument (session.armedTrack()) >= 0)
        return start();

    // Las grabaciones se guardan junto al proyecto, asi que hace falta uno.
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle ("Guarda antes de grabar")
                                      .withMessage (text ("Las grabaciones se guardan junto al proyecto. ¿Guardarlo ahora?"))
                                      .withButton ("Guardar y grabar", 1)
                                      .withButton ("Cancelar", 0)
                                      .withAssociatedComponent (this),
                                  [this, start] (int button) { if (button == 1) save (start); });
}

void MainComponent::confirmDiscard (std::function<void()> then)
{
    if (session.isRecording())
        session.pause();

    if (! session.hasUnsavedChanges())
        return then();

    // Resultado: 1 = Guardar, 2 = No guardar, 0 = Cancelar.
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Cambios sin guardar")
                                      .withMessage (text ("¿Guardar los cambios del proyecto?"))
                                      .withButton ("Guardar", 1)
                                      .withButton ("No guardar", 2)
                                      .withButton ("Cancelar", 0)
                                      .withAssociatedComponent (this),
                                  [this, then] (int button)
                                  {
                                      if (button == 1)      save (then);
                                      else if (button == 2) then();
                                  });
}

void MainComponent::save (std::function<void()> then)
{
    auto write = [this, then] (const juce::File& file)
    {
        const auto result = session.saveProject (file);
        report (result);

        if (result.wasOk() && then)
            then();
    };

    if (session.projectFile() != juce::File())
        return write (session.projectFile());

    chooser = std::make_unique<juce::FileChooser> ("Guardar proyecto",
                                                   documents().getChildFile (text ("Mi canción.openstudio")),
                                                   "*.openstudio");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [write] (const juce::FileChooser& c)
                          {
                              if (const auto file = c.getResult(); file != juce::File())
                                  write (file.withFileExtension (ProjectService::fileExtension));
                          });
}

void MainComponent::chooseProject()
{
    chooser = std::make_unique<juce::FileChooser> ("Abrir proyecto", documents(), "*.openstudio");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& c)
                          {
                              if (const auto file = c.getResult(); file != juce::File())
                                  open (file);
                          });
}

void MainComponent::chooseAudio()
{
    chooser = std::make_unique<juce::FileChooser> ("Importar audio", documents(),
                                                   "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& c)
                          {
                              if (const auto file = c.getResult(); file != juce::File())
                                  import (file, session.armedTrack(), session.positionSeconds());
                          });
}

void MainComponent::showAudioSettings()
{
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (
        session.engine().getDeviceManager().deviceManager,
        0, 2,           // entradas para grabar
        2, 2,
        false, false, true, false);
    selector->setSize (520, 360);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (selector.release());
    options.dialogTitle = "Ajustes de audio";
    options.dialogBackgroundColour = theme::panel;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
}
}
