#include "MainComponent.h"

namespace openstudio
{
namespace
{
    juce::String text (const char* utf8)    { return juce::String::fromUTF8 (utf8); }

    juce::File documents()    { return juce::File::getSpecialLocation (juce::File::userMusicDirectory); }
}

MainComponent::MainComponent (Session& s) : session (s)
{
    bar.onRecord = [this] { toggleRecord(); };
    bar.onNew  = [this] { confirmDiscard ([this] { session.newProject(); }); };
    bar.onOpen = [this] { confirmDiscard ([this] { chooseProject(); }); };
    bar.onSave = [this] { save(); };
    bar.onAudioSettings = [this] { showAudioSettings(); };
    timeline.onFileDropped = [this] (juce::File f, int track, double seconds) { import (f, track, seconds); };

    auto setup = [this] (juce::TextButton& button, const char* label, const char* help, std::function<void()> action)
    {
        button.setButtonText (text (label));
        button.setTooltip (text (help));
        button.onClick = std::move (action);
        button.setWantsKeyboardFocus (false);
        addAndMakeVisible (button);
    };

    setup (addTrackButton, "+ Pista", "Añadir una pista", [this] { session.addTrack(); });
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
    snapButton.setClickingTogglesState (true);
    snapButton.setToggleState (true, juce::dontSendNotification);
    snapButton.setColour (juce::TextButton::buttonOnColourId, theme::accent);
    snapButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);

    status.setColour (juce::Label::textColourId, theme::dimText);

    addAndMakeVisible (bar);
    addAndMakeVisible (timeline);
    addAndMakeVisible (status);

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

    place (addTrackButton, 80);
    place (importButton, 130, 20);
    place (splitButton, 72);
    place (duplicateButton, 82);
    place (deleteButton, 68, 20);
    place (undoButton, 86);
    place (redoButton, 80);
    zoomInButton.setBounds (tools.removeFromRight (32));
    tools.removeFromRight (4);
    zoomOutButton.setBounds (tools.removeFromRight (32));
    tools.removeFromRight (16);
    snapButton.setBounds (tools.removeFromRight (130));
    timeline.setBounds (area);
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)                                      { bar.togglePlay(); return true; }
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0))  { bar.onSave();     return true; }
    if (key == juce::KeyPress ('o', juce::ModifierKeys::commandModifier, 0))  { bar.onOpen();     return true; }
    if (key == juce::KeyPress ('n', juce::ModifierKeys::commandModifier, 0))  { bar.onNew();      return true; }

    const auto command = juce::ModifierKeys::commandModifier;

    if (key == juce::KeyPress ('r', 0, 0))                                                      { toggleRecord(); return true; }
    if (key == juce::KeyPress ('s', 0, 0))                                                      { timeline.splitSelected(); return true; }
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)                { timeline.deleteSelected(); return true; }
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

    for (auto* b : { &addTrackButton, &importButton, &undoButton, &redoButton })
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

    if (session.projectFile() != juce::File())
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
