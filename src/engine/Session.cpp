#include "Session.h"

namespace openstudio
{
namespace
{
    juce::File untitledFile()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile (juce::String ("OpenStudio-sin-titulo") + ProjectService::fileExtension);
    }

    te::TimePosition at (double seconds)    { return te::TimePosition::fromSeconds (seconds); }
}

Session::Session (EngineHost& h) : host (h), projects (h)
{
    newProject();
}

Session::~Session()
{
    adopt (nullptr);
}

void Session::adopt (std::unique_ptr<te::Edit> next)
{
    if (edit != nullptr)
    {
        edit->getTransport().stop (false, false);

        if (auto* context = edit->getTransport().getCurrentPlaybackContext())
            context->masterLevels.removeClient (meter);

        edit->getTransport().freePlaybackContext();
    }

    meter.reset();
    starting = false;
    inputsReady = false;                       // el proyecto nuevo se prepara al listar entradas
    edit = std::move (next);
    armed = {};

    // Suelta los audios del proyecto anterior: Windows no deja mover ni renombrar su carpeta
    // mientras sigan abiertos.
    host.engine().getAudioFileManager().releaseAllFiles();

    if (edit != nullptr)
    {
        edit->ensureNumberOfAudioTracks (1);
        nameNewTracks();
        edit->getUndoManager().clearUndoHistory();
    }
}

void Session::newProject()
{
    adopt (projects.createProject (untitledFile()));
    edit->clickTrackEnabled = false;
    file = juce::File();
    dirty = false;
}

juce::Result Session::openProject (const juce::File& source)
{
    auto result = juce::Result::ok();
    auto loaded = projects.open (source, result);

    if (loaded == nullptr)
        return result;                             // el proyecto actual no se toca

    adopt (std::move (loaded));
    file = source;
    dirty = false;

    juce::StringArray missing;

    for (const auto& c : clips())
        if (! c.file.existsAsFile())
            missing.addIfNotAlreadyThere (c.file.getFullPathName());

    if (! missing.isEmpty())
        return juce::Result::fail ("Proyecto abierto, pero faltan audios:\n" + missing.joinIntoString ("\n"));

    return juce::Result::ok();
}

juce::File Session::mediaFolder() const
{
    if (file == juce::File())
        return {};

    return file.getSiblingFile (file.getFileNameWithoutExtension() + " - audios");
}

juce::Result Session::saveProject (const juce::File& target)
{
    if (isRecording())
        pause();

    const auto previous = file;
    file = target;
    edit->editFileRetriever = [target] { return target; };
    const auto media = mediaFolder();
    std::map<juce::String, juce::File> copied;

    for (const auto& info : clips())
    {
        if (! info.file.existsAsFile() || info.file.isAChildOf (media))
            continue;

        auto& copy = copied[info.file.getFullPathName()];

        if (copy == juce::File())
        {
            if (! media.createDirectory())
            {
                file = previous;
                return juce::Result::fail ("No se pudo crear la carpeta: " + media.getFullPathName());
            }

            copy = media.getNonexistentChildFile (info.file.getFileNameWithoutExtension(), info.file.getFileExtension());

            if (! info.file.copyFileTo (copy))
            {
                file = previous;
                return juce::Result::fail ("No se pudo copiar el audio: " + info.file.getFileName());
            }
        }

        // Ruta relativa: la carpeta del proyecto se puede mover entera.
        clip (info.id)->getSourceFileReference().setToFile (copy, te::SourceFileReference::PathStyle::alwaysRelative, false);
    }

    const auto result = projects.save (*edit, target);

    if (result.wasOk())
        dirty = false;
    else
        file = previous;

    return result;
}

//==============================================================================
te::AudioTrack* Session::track (int index) const
{
    return te::getAudioTracks (*edit)[index];
}

int Session::numTracks() const    { return te::getAudioTracks (*edit).size(); }

void Session::beginChange()
{
    edit->getUndoManager().beginNewTransaction();
    dirty = true;
}

void Session::addTrack()
{
    beginChange();
    edit->ensureNumberOfAudioTracks (numTracks() + 1);
    nameNewTracks();
}

void Session::nameNewTracks()
{
    // El motor llama «Track N» a las pistas sin nombre; aqui se les pone uno en espanol.
    juce::StringArray used;

    for (int i = 0; i < numTracks(); ++i)
        used.add (trackName (i));

    for (int i = 0, number = 1; i < numTracks(); ++i)
        if (auto* t = track (i); t != nullptr && t->state.getProperty (te::IDs::name).toString().isEmpty())
        {
            while (used.contains ("Pista " + juce::String (number)))
                ++number;

            t->setName ("Pista " + juce::String (number));
            used.add ("Pista " + juce::String (number));
        }
}

void Session::removeTrack (int index)
{
    if (auto* t = track (index); t != nullptr && numTracks() > 1 && ! isRecording())
    {
        beginChange();
        edit->deleteTrack (t);
    }
}

juce::String Session::trackName (int index) const
{
    auto* t = track (index);
    return t != nullptr ? t->getName() : juce::String();
}

void Session::setTrackName (int index, const juce::String& name)
{
    if (auto* t = track (index); t != nullptr && name.isNotEmpty() && name != t->getName())
    {
        beginChange();
        t->setName (name);
    }
}

bool Session::trackMuted (int i) const    { auto* t = track (i); return t != nullptr && t->isMuted (false); }
bool Session::trackSolo (int i) const     { auto* t = track (i); return t != nullptr && t->isSolo (false); }

void Session::setTrackMuted (int i, bool on)
{
    if (auto* t = track (i); t != nullptr && on != t->isMuted (false))
    {
        beginChange();
        t->setMute (on);
    }
}

void Session::setTrackSolo (int i, bool on)
{
    if (auto* t = track (i); t != nullptr && on != t->isSolo (false))
    {
        beginChange();
        t->setSolo (on);
    }
}

float Session::trackVolumeDb (int i) const
{
    if (auto* t = track (i))
        if (auto* volume = t->getVolumePlugin())
            return juce::jlimit (minVolumeDb, maxVolumeDb, volume->getVolumeDb());

    return 0.0f;
}

void Session::setTrackVolumeDb (int i, float db)
{
    db = juce::jlimit (minVolumeDb, maxVolumeDb, db);

    if (auto* t = track (i); t != nullptr && std::abs (db - trackVolumeDb (i)) >= 0.05f)
        if (auto* volume = t->getVolumePlugin())
        {
            volume->setVolumeDb (db <= minVolumeDb ? -100.0f : db);
            dirty = true;
        }
}

int Session::armedTrack() const
{
    const auto tracks = te::getAudioTracks (*edit);

    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i]->itemID == armed)
            return i;

    return 0;
}

void Session::setArmedTrack (int i)
{
    if (auto* t = track (i))
    {
        armed = t->itemID;
        armQuietly();
    }
}

//==============================================================================
std::vector<ClipInfo> Session::clips() const
{
    std::vector<ClipInfo> result;
    const auto tracks = te::getAudioTracks (*edit);

    for (int i = 0; i < tracks.size(); ++i)
        for (auto* c : tracks[i]->getClips())
            if (auto* wave = dynamic_cast<te::WaveAudioClip*> (c))
            {
                const auto position = wave->getPosition();
                result.push_back ({ wave->itemID.getRawID(), i,
                                    position.getStart().inSeconds(), position.getEnd().inSeconds(),
                                    position.getOffset().inSeconds(),
                                    wave->getName(), wave->getSourceFileReference().getFile() });
            }

    return result;
}

te::WaveAudioClip* Session::clip (juce::uint64 id) const
{
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips())
            if (c->itemID.getRawID() == id)
                return dynamic_cast<te::WaveAudioClip*> (c);

    return nullptr;
}

juce::Result Session::importAudio (const juce::File& source, int trackIndex, double startSeconds)
{
    const te::AudioFile info (host.engine(), source);

    if (! source.existsAsFile() || ! info.isValid() || info.getLength() <= 0.0)
        return juce::Result::fail ("No se puede leer como audio: " + source.getFileName());

    auto* t = track (trackIndex);

    if (t == nullptr)
        return juce::Result::fail ("La pista no existe.");

    beginChange();
    startSeconds = juce::jmax (0.0, startSeconds);
    const te::ClipPosition position { { at (startSeconds), at (startSeconds + info.getLength()) }, te::TimeDuration() };

    auto added = t->insertWaveClip (source.getFileNameWithoutExtension(), source, position, false);

    if (added == nullptr)
        return juce::Result::fail (juce::String::fromUTF8 ("No se pudo añadir el audio."));

    // El audio se queda en su segundo aunque cambie el tempo.
    added->setSyncType (te::Clip::syncAbsolute);
    added->getSourceFileReference().setToFile (source, te::SourceFileReference::PathStyle::alwaysAbsolute, false);
    return juce::Result::ok();
}

void Session::moveClip (juce::uint64 id, double newStart, int newTrack)
{
    auto* c = clip (id);
    auto* destination = track (newTrack);

    if (c == nullptr || destination == nullptr)
        return;

    beginChange();

    if (c->getClipTrack() != destination)
        c->moveTo (*destination);

    c->setStart (at (juce::jmax (0.0, newStart)), false, true);
}

void Session::trimClip (juce::uint64 id, double newStart, double newEnd)
{
    auto* c = clip (id);

    if (c == nullptr)
        return;

    const auto position = c->getPosition();
    const auto oldStart = position.getStart().inSeconds();
    const auto offset = position.getOffset().inSeconds();
    const auto sourceLength = te::AudioFile (host.engine(), c->getSourceFileReference().getFile()).getLength();

    // No se puede destapar audio anterior al principio del archivo ni posterior a su final.
    newStart = juce::jmax (newStart, oldStart - offset, 0.0);
    newStart = juce::jmin (newStart, position.getEnd().inSeconds() - minClipSeconds);
    const auto newOffset = offset + (newStart - oldStart);

    if (sourceLength > 0.0)
        newEnd = juce::jmin (newEnd, newStart + sourceLength - newOffset);

    newEnd = juce::jmax (newEnd, newStart + minClipSeconds);

    beginChange();
    c->setPosition ({ { at (newStart), at (newEnd) }, te::TimeDuration::fromSeconds (newOffset) });
}

bool Session::splitClip (juce::uint64 id, double seconds)
{
    auto* c = clip (id);

    if (c == nullptr
         || seconds < c->getPosition().getStart().inSeconds() + minClipSeconds
         || seconds > c->getPosition().getEnd().inSeconds() - minClipSeconds)
        return false;

    beginChange();
    return c->getClipTrack()->splitClip (*c, at (seconds)) != nullptr;
}

void Session::duplicateClip (juce::uint64 id)
{
    auto* c = clip (id);

    if (c == nullptr)
        return;

    beginChange();
    const auto position = c->getPosition();
    const auto length = position.getLength().inSeconds();
    const auto start = position.getEnd().inSeconds();
    const auto source = c->getSourceFileReference().getFile();
    const bool relative = file != juce::File() && source.isAChildOf (mediaFolder());

    if (auto copy = dynamic_cast<te::AudioTrack*> (c->getClipTrack())
                        ->insertWaveClip (c->getName(), source,
                                          { { at (start), at (start + length) }, position.getOffset() }, false))
    {
        copy->setSyncType (te::Clip::syncAbsolute);
        copy->getSourceFileReference().setToFile (source, relative ? te::SourceFileReference::PathStyle::alwaysRelative
                                                                  : te::SourceFileReference::PathStyle::alwaysAbsolute, false);
    }
}

void Session::deleteClip (juce::uint64 id)
{
    if (auto* c = clip (id))
    {
        beginChange();
        c->removeFromParent();
    }
}

double Session::lengthSeconds() const
{
    double length = 0.0;

    for (const auto& c : clips())
        length = juce::jmax (length, c.end);

    return length;
}

void Session::undo()
{
    if (! isRecording() && edit->getUndoManager().undo())
        dirty = true;
}

void Session::redo()
{
    if (! isRecording() && edit->getUndoManager().redo())
        dirty = true;
}

//==============================================================================
void Session::ensureInputsOpen()
{
    auto& dm = host.engine().getDeviceManager();
    auto& devices = dm.deviceManager;
    auto* device = devices.getCurrentAudioDevice();

    // Los ajustes guardados por versiones anteriores no abrian ninguna entrada.
    if (device != nullptr && device->getActiveInputChannels().isZero())
    {
        auto setup = devices.getAudioDeviceSetup();

        if (setup.inputDeviceName.isEmpty())
            if (auto* type = devices.getCurrentDeviceTypeObject())
                setup.inputDeviceName = type->getDeviceNames (true)[juce::jmax (0, type->getDefaultDeviceIndex (true))];

        setup.useDefaultInputChannels = false;
        setup.inputChannels.setRange (0, 2, true);
        devices.setAudioDeviceSetup (setup, true);
        dm.dispatchPendingUpdates();
    }

    // Entradas en mono: un microfono o guitarra se oye por los dos altavoces.
    bool changed = false;

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto* wave = dm.getWaveInDevice (i))
        {
            if (! wave->isEnabled())
            {
                wave->setEnabled (true);
                changed = true;
            }
        }

    if (changed)
        dm.dispatchPendingUpdates();
}

juce::StringArray Session::inputNames()
{
    ensureInputsOpen();
    juce::StringArray names;
    auto& dm = host.engine().getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto* wave = dm.getWaveInDevice (i))
            names.add (wave->getName());

    if (! names.isEmpty() && ! inputsReady)
    {
        inputsReady = true;
        armQuietly();
    }

    return names;
}

void Session::setInput (int index)
{
    inputIndex = juce::jmax (0, index);
    armQuietly();
}

void Session::setMonitoring (bool on)
{
    monitor = on;
    auto& dm = host.engine().getDeviceManager();

    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto* wave = dm.getWaveInDevice (i))
            wave->setMonitorMode (on && i == inputIndex ? te::InputDevice::MonitorMode::on
                                                        : te::InputDevice::MonitorMode::off);
}

juce::Result Session::armInput()
{
    ensureInputsOpen();
    auto& dm = host.engine().getDeviceManager();
    auto* wave = dm.getWaveInDevice (juce::jmin (inputIndex, dm.getNumWaveInDevices() - 1));
    auto* destination = track (armedTrack());

    if (wave == nullptr || destination == nullptr)
        return juce::Result::fail (juce::String::fromUTF8 ("No hay ninguna entrada de audio. Conecta un microfono y revisa «Audio...»."));

    setMonitoring (monitor);
    edit->getTransport().ensureContextAllocated();
    bool found = false;

    // Solo se toca lo que cambia: cada cambio hace que el motor reajuste la grabacion mas tarde.
    for (auto* instance : edit->getAllInputDevices())
    {
        const bool chosen = &instance->getInputDevice() == wave;

        for (const auto targetID : instance->getTargets())
            if (! chosen || targetID != destination->itemID)
            {
                if (auto removed = instance->removeTarget (targetID, nullptr); removed.failed())
                    return removed;
            }

        if (! chosen)
            continue;

        found = true;

        if (! instance->getTargets().contains (destination->itemID))
            if (auto target = instance->setTarget (destination->itemID, true, nullptr, 0); ! target)
                return juce::Result::fail (target.error());

        if (! instance->isRecordingEnabled (destination->itemID))
            instance->setRecordingEnabled (destination->itemID, true);
    }

    if (! found)
        return juce::Result::fail (juce::String::fromUTF8 ("La entrada elegida no esta disponible. Revisa «Audio...»."));

    return juce::Result::ok();
}

void Session::armQuietly()
{
    // Solo cuando las entradas ya estan abiertas; los errores se avisan al pulsar Grabar.
    if (inputsReady && ! isRecording() && ! starting)
    {
        armInput();
    }
}

void Session::startRecording (std::function<void (juce::Result)> done)
{
    if (! done)
        done = [] (juce::Result) {};

    if (isRecording() || starting)
        return done (juce::Result::ok());

    if (file == juce::File())
        return done (juce::Result::fail ("Guarda el proyecto antes de grabar."));

    if (auto armedOk = armInput(); armedOk.failed())
        return done (armedOk);

    // Al armar una pista o cambiar de entrada, el motor deja un ajuste pendiente; si se ejecuta
    // con la grabacion ya en marcha, corta la toma. Se le da tiempo a terminar antes de grabar,
    // aunque el cambio lo haya hecho una llamada anterior.
    starting = true;

    juce::Timer::callAfterDelay (250, [weak = juce::WeakReference<Session> (this), current = edit.get(), done]
    {
        // Se cancela si entretanto se ha parado o cambiado de proyecto.
        if (weak != nullptr && weak->starting && weak->edit.get() == current)
        {
            weak->starting = false;
            done (weak->beginRecording());
        }
    });
}

juce::Result Session::beginRecording()
{
    if (! mediaFolder().createDirectory())
        return juce::Result::fail ("No se pudo crear la carpeta de audios del proyecto.");

    pause();
    auto& dm = host.engine().getDeviceManager();

    if (auto* wave = dm.getWaveInDevice (juce::jmin (inputIndex, dm.getNumWaveInDevices() - 1)))
        wave->setFilenameMask (mediaFolder().getFullPathName() + juce::File::getSeparatorString() + "%track%_toma_%take%");

    auto& transport = edit->getTransport();
    transport.ensureContextAllocated();
    edit->getUndoManager().beginNewTransaction();
    recordStart = positionSeconds();
    transport.record (false);

    if (! transport.isRecording())
        return juce::Result::fail (juce::String::fromUTF8 ("El motor no pudo empezar a grabar. Revisa la entrada en «Audio...»."));

    dirty = true;
    return juce::Result::ok();
}

bool Session::isRecording() const    { return edit->getTransport().isRecording(); }

//==============================================================================
void Session::play()
{
    edit->getTransport().ensureContextAllocated();
    edit->getTransport().play (false);
}

void Session::pause()
{
    starting = false;
    edit->getTransport().stop (false, false);
}
bool Session::isPlaying() const  { return edit->getTransport().isPlaying(); }

void Session::stop()
{
    pause();
    setPositionSeconds (0.0);
}

double Session::positionSeconds() const
{
    return edit->getTransport().getPosition().inSeconds();
}

void Session::setPositionSeconds (double seconds)
{
    if (! isRecording())
        edit->getTransport().setPosition (at (juce::jmax (0.0, seconds)));
}

double Session::tempo() const
{
    return edit->tempoSequence.getTempo (0)->getBpm();
}

void Session::setTempo (double bpm)
{
    bpm = juce::jlimit (20.0, 300.0, bpm);

    if (std::abs (bpm - tempo()) < 0.001 || isRecording())
        return;

    edit->tempoSequence.getTempo (0)->setBpm (bpm);
    dirty = true;
}

bool Session::metronome() const  { return edit->clickTrackEnabled.get(); }

void Session::setMetronome (bool on)
{
    if (on == metronome())
        return;

    edit->clickTrackEnabled = on;
    dirty = true;
}

float Session::volumeDb() const
{
    return juce::jlimit (minVolumeDb, maxVolumeDb, edit->getMasterVolumePlugin()->getVolumeDb());
}

void Session::setVolumeDb (float db)
{
    db = juce::jlimit (minVolumeDb, maxVolumeDb, db);

    if (std::abs (db - volumeDb()) < 0.05f)
        return;

    // El minimo del control significa silencio total.
    edit->getMasterVolumePlugin()->setVolumeDb (db <= minVolumeDb ? -100.0f : db);
    dirty = true;
}

std::pair<float, float> Session::readOutputLevelsDb()
{
    if (auto* context = edit->getTransport().getCurrentPlaybackContext())
    {
        // El motor puede recrear el contexto; se vuelve a registrar el medidor sin duplicarlo.
        context->masterLevels.removeClient (meter);
        context->masterLevels.addClient (meter);
    }

    return { meter.getAndClearAudioLevel (0).dB, meter.getAndClearAudioLevel (1).dB };
}
}
