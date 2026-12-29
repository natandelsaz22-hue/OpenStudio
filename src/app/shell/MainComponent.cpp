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
    bar.onNew  = [this] { confirmDiscard ([this] { session.newProject(); }); };
    bar.onOpen = [this] { confirmDiscard ([this] { chooseProject(); }); };
    bar.onSave = [this] { save(); };
    bar.onAudioSettings = [this] { showAudioSettings(); };
    view.onChooseFile = [this] { chooseAudio(); };
    view.onFileDropped = [this] (juce::File f) { import (f); };

    status.setColour (juce::Label::textColourId, theme::dimText);

    addAndMakeVisible (bar);
    addAndMakeVisible (view);
    addAndMakeVisible (status);

    setWantsKeyboardFocus (true);
    setSize (1100, 640);
    startTimerHz (30);
    timerCallback();
}

void MainComponent::timerCallback()
{
    // Al terminar el audio se para solo, salvo que el metronomo siga marcando.
    if (const auto length = session.audioLengthSeconds();
        session.isPlaying() && ! session.metronome() && length > 0.0 && session.positionSeconds() >= length)
        session.stop();

    bar.refresh();
    view.refresh();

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
    view.setBounds (area);
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::spaceKey)                                      { bar.togglePlay(); return true; }
    if (key == juce::KeyPress ('s', juce::ModifierKeys::commandModifier, 0))  { bar.onSave();     return true; }
    if (key == juce::KeyPress ('o', juce::ModifierKeys::commandModifier, 0))  { bar.onOpen();     return true; }
    if (key == juce::KeyPress ('n', juce::ModifierKeys::commandModifier, 0))  { bar.onNew();      return true; }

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

void MainComponent::import (const juce::File& file)
{
    auto doImport = [this, file] { report (session.importAudio (file)); };

    if (session.audioFile() == juce::File())
        return doImport();

    // Resultado: 1 = Sustituir, 0 = Cancelar.
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Sustituir audio")
                                      .withMessage (text ("Esta versión admite un solo audio. ¿Sustituir el actual?"))
                                      .withButton ("Sustituir", 1)
                                      .withButton ("Cancelar", 0)
                                      .withAssociatedComponent (this),
                                  [doImport] (int button) { if (button == 1) doImport(); });
}

void MainComponent::confirmDiscard (std::function<void()> then)
{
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
                                  import (file);
                          });
}

void MainComponent::showAudioSettings()
{
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (
        session.engine().getDeviceManager().deviceManager,
        0, 0,           // sin entradas hasta la grabacion (Fase 3)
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
