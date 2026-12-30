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

struct Session::MidiKeyboards : public te::PhysicalMidiInputDevice::Listener
{
    explicit MidiKeyboards (Session& s) : session (&s) {}

    ~MidiKeyboards() override
    {
        for (auto& device : devices)
            device->removeListener (this);
    }

    // Llega por el hilo MIDI: se pasa al de la interfaz, que es el unico que usa Session.
    void handleIncomingMidiMessage (const juce::MidiMessage& message) override
    {
        if (! message.isNoteOnOrOff())
            return;

        juce::MessageManager::callAsync ([weak = session, message]
        {
            if (auto* s = weak.get())
            {
                if (message.isNoteOn())
                    s->playNote (s->armedTrack(), message.getNoteNumber(), message.getVelocity());
                else
                    s->releaseNote (s->armedTrack(), message.getNoteNumber());
            }
        });
    }

    juce::WeakReference<Session> session;
    std::vector<std::shared_ptr<te::PhysicalMidiInputDevice>> devices;
};

Session::Session (EngineHost& h) : host (h), projects (h)
{
    newProject();
}

Session::~Session()
{
    keyboards.reset();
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
    recordingNotes = false;
    played.clear();
    inputsReady = false;                       // el proyecto nuevo se prepara al listar entradas
    edit = std::move (next);
    trackMeters.clear();                       // los medidores del proyecto anterior ya no existen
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
        if (! c.midi && ! c.file.existsAsFile())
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
        dynamic_cast<te::AudioClipBase*> (clip (info.id))->getSourceFileReference().setToFile (copy, te::SourceFileReference::PathStyle::alwaysRelative, false);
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
        {
            const auto position = c->getPosition();
            ClipInfo info { c->itemID.getRawID(), i, position.getStart().inSeconds(), position.getEnd().inSeconds(),
                            position.getOffset().inSeconds(), c->getName(), {}, false, {} };

            if (auto* wave = dynamic_cast<te::WaveAudioClip*> (c))
            {
                info.file = wave->getSourceFileReference().getFile();
            }
            else if (auto* midi = dynamic_cast<te::MidiClip*> (c))
            {
                info.midi = true;
                const auto offset = midi->getOffsetInBeats().inBeats();
                const auto length = position.getLength().inSeconds() / beatSeconds();

                // Solo las notas que empiezan dentro del clip: las demas no suenan.
                for (auto* n : midi->getSequence().getNotes())
                    if (const auto start = n->getStartBeat().inBeats() - offset; start > -0.001 && start < length - 0.001)
                        info.notes.push_back ({ (juce::uint64) (juce::pointer_sized_uint) n, n->getNoteNumber(),
                                                start, n->getLengthBeats().inBeats(), n->getVelocity() });
            }
            else
            {
                continue;
            }

            result.push_back (std::move (info));
        }

    return result;
}

te::Clip* Session::clip (juce::uint64 id) const
{
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips())
            if (c->itemID.getRawID() == id)
                return c;

    return nullptr;
}

te::MidiClip* Session::midiClip (juce::uint64 id) const    { return dynamic_cast<te::MidiClip*> (clip (id)); }

te::MidiNote* Session::noteIn (te::MidiClip& c, juce::uint64 id) const
{
    for (auto* n : c.getSequence().getNotes())
        if ((juce::uint64) (juce::pointer_sized_uint) n == id)
            return n;

    return nullptr;
}

//==============================================================================
juce::StringArray vocalPresetNames()
{
    return { "Voz clara", juce::String::fromUTF8 ("Voz urbana (afinada)"), "Voz suave" };
}

float Session::trackPan (int i) const
{
    if (auto* t = track (i))
        if (auto* volume = t->getVolumePlugin())
            return volume->getPan();

    return 0.0f;
}

void Session::setTrackPan (int i, float pan)
{
    pan = juce::jlimit (-1.0f, 1.0f, pan);

    if (auto* t = track (i); t != nullptr && std::abs (pan - trackPan (i)) >= 0.005f)
        if (auto* volume = t->getVolumePlugin())
        {
            volume->setPan (pan);
            dirty = true;
        }
}

float Session::readTrackLevelDb (int i)
{
    if (auto* t = track (i))
        if (auto* meterPlugin = t->getLevelMeterPlugin())
        {
            auto& client = trackMeters[t->itemID.getRawID()];

            if (client == nullptr)
                client = std::make_unique<te::LevelMeasurer::Client>();

            meterPlugin->measurer.removeClient (*client);
            meterPlugin->measurer.addClient (*client);
            return juce::jmax (client->getAndClearAudioLevel (0).dB, client->getAndClearAudioLevel (1).dB);
        }

    return -100.0f;
}

te::PluginList* Session::pluginsOf (int channel) const
{
    if (channel == masterChannel)
        return &edit->getMasterPluginList();

    auto* t = track (channel);
    return t != nullptr ? &t->pluginList : nullptr;
}

std::vector<EffectPlugin*> Session::effectsOn (int channel) const
{
    std::vector<EffectPlugin*> result;

    if (auto* list = pluginsOf (channel))
        for (auto* plugin : *list)
            if (auto* effect = dynamic_cast<EffectPlugin*> (plugin))
                result.push_back (effect);

    return result;
}

EffectPlugin* Session::effectAt (int channel, int index) const
{
    const auto effects = effectsOn (channel);
    return juce::isPositiveAndBelow (index, (int) effects.size()) ? effects[(size_t) index] : nullptr;
}

int Session::numEffects (int channel) const    { return (int) effectsOn (channel).size(); }

EffectType Session::effectType (int channel, int index) const
{
    auto* effect = effectAt (channel, index);
    return effect != nullptr ? effect->type() : EffectType::equaliser;
}

void Session::insertEffect (int channel, EffectType type, const std::vector<float>& values)
{
    auto* list = pluginsOf (channel);

    if (list == nullptr)
        return;

    // En una pista van antes del volumen (y despues del instrumento y de los efectos ya puestos).
    int position = list->size();

    if (channel != masterChannel)
        if (auto* volume = track (channel)->getVolumePlugin())
            position = list->indexOf (volume);

    auto plugin = edit->getPluginCache().createNewPlugin (EffectPlugin::xmlTypeName, {});

    if (plugin == nullptr)
        return;

    list->insertPlugin (plugin, position, nullptr);
    auto& effect = dynamic_cast<EffectPlugin&> (*plugin);
    effect.setType (type);

    for (int i = 0; i < (int) values.size(); ++i)
        effect.setValue (i, values[(size_t) i]);
}

void Session::addEffect (int channel, EffectType type)
{
    if (isRecording() || numEffects (channel) >= 8)
        return;

    beginChange();
    insertEffect (channel, type, {});
}

void Session::removeEffect (int channel, int index)
{
    if (auto* effect = effectAt (channel, index); effect != nullptr && ! isRecording())
    {
        beginChange();
        effect->deleteFromParent();
    }
}

bool Session::effectEnabled (int channel, int index) const
{
    auto* effect = effectAt (channel, index);
    return effect != nullptr && effect->isEnabled();
}

void Session::setEffectEnabled (int channel, int index, bool on)
{
    if (auto* effect = effectAt (channel, index); effect != nullptr && effect->isEnabled() != on)
    {
        beginChange();
        effect->setEnabled (on);
    }
}

float Session::effectValue (int channel, int index, int param) const
{
    auto* effect = effectAt (channel, index);
    return effect != nullptr ? effect->value (param) : 0.0f;
}

void Session::setEffectValue (int channel, int index, int param, float v, bool newStep)
{
    if (auto* effect = effectAt (channel, index); effect != nullptr && ! juce::exactlyEqual (effect->value (param), v))
    {
        if (newStep)
            beginChange();

        effect->setValue (param, v);
        dirty = true;
    }
}

void Session::applyVocalPreset (int index, VocalPreset preset)
{
    if (track (index) == nullptr || instrumentOn (index) != nullptr || isRecording())
        return;

    beginChange();

    for (auto* effect : effectsOn (index))
        effect->deleteFromParent();

    using T = EffectType;

    switch (preset)
    {
        case VocalPreset::clear:
            insertEffect (index, T::lowCut, { 90 });
            insertEffect (index, T::gate, { -48 });
            insertEffect (index, T::compressor, { -20, 3, 5 });
            insertEffect (index, T::equaliser, { -2, 1, 3 });
            insertEffect (index, T::reverb, { 35, 15 });
            break;

        case VocalPreset::urban:
            insertEffect (index, T::lowCut, { 100 });
            insertEffect (index, T::pitch, { 0, 0, 0 });
            insertEffect (index, T::compressor, { -24, 5, 7 });
            insertEffect (index, T::equaliser, { -3, 0, 4 });
            insertEffect (index, T::echo, { (float) juce::jlimit (50.0, 1000.0, beatSeconds() * 750.0), 25, 15 });
            insertEffect (index, T::reverb, { 40, 18 });
            break;

        case VocalPreset::soft:
            insertEffect (index, T::lowCut, { 80 });
            insertEffect (index, T::compressor, { -18, 2.5f, 3 });
            insertEffect (index, T::equaliser, { 1, -1, 2 });
            insertEffect (index, T::reverb, { 70, 35 });
            break;
    }
}

//==============================================================================
InstrumentPlugin* Session::instrumentOn (int index) const
{
    if (auto* t = track (index))
        return t->pluginList.findFirstPluginOfType<InstrumentPlugin>();

    return nullptr;
}

int Session::trackInstrument (int index) const
{
    auto* plugin = instrumentOn (index);
    return plugin != nullptr ? (int) plugin->kind() : -1;
}

void Session::addInstrumentTrack (InstrumentPlugin::Kind kind)
{
    if (isRecording())
        return;

    beginChange();
    const auto index = numTracks();
    edit->ensureNumberOfAudioTracks (index + 1);
    auto* t = track (index);
    auto plugin = edit->getPluginCache().createNewPlugin (InstrumentPlugin::xmlTypeName, {});

    if (t == nullptr || plugin == nullptr)
        return;

    t->pluginList.insertPlugin (plugin, 0, nullptr);
    dynamic_cast<InstrumentPlugin&> (*plugin).setKind (kind);

    juce::StringArray used;

    for (int i = 0; i < index; ++i)
        used.add (trackName (i));

    const auto base = InstrumentPlugin::names()[(int) kind];
    auto name = base;

    for (int number = 2; used.contains (name); ++number)
        name = base + " " + juce::String (number);

    t->setName (name);
    setArmedTrack (index);
}

void Session::setTrackInstrument (int index, InstrumentPlugin::Kind kind)
{
    if (auto* plugin = instrumentOn (index); plugin != nullptr && plugin->kind() != kind && ! isRecording())
    {
        beginChange();
        plugin->setKind (kind);
    }
}

void Session::playNote (int index, int pitch, int velocity)
{
    auto* t = track (index);

    if (t == nullptr || instrumentOn (index) == nullptr || pitch < 0 || pitch > 127)
        return;

    edit->getTransport().ensureContextAllocated();
    t->injectLiveMidiMessage (juce::MidiMessage::noteOn (1, pitch, (juce::uint8) juce::jlimit (1, 127, velocity)), {});

    if (recordingNotes && index == armedTrack())
        played.push_back ({ pitch, velocity, positionSeconds(), -1.0 });
}

void Session::releaseNote (int index, int pitch)
{
    auto* t = track (index);

    if (t == nullptr || instrumentOn (index) == nullptr || pitch < 0 || pitch > 127)
        return;

    t->injectLiveMidiMessage (juce::MidiMessage::noteOff (1, pitch), {});

    for (auto& n : played)
        if (n.pitch == pitch && n.end < 0.0 && index == armedTrack())
            n.end = positionSeconds();
}

void Session::connectMidiKeyboards()
{
    if (keyboards == nullptr)
        keyboards = std::make_unique<MidiKeyboards> (*this);

    for (const auto& device : host.engine().getDeviceManager().getMidiInDevices())
        if (auto physical = std::dynamic_pointer_cast<te::PhysicalMidiInputDevice> (device))
            if (std::find (keyboards->devices.begin(), keyboards->devices.end(), physical) == keyboards->devices.end())
            {
                physical->addListener (keyboards.get());
                keyboards->devices.push_back (physical);
            }
}

juce::uint64 Session::createMidiClip (int index, double startSeconds, double length)
{
    auto* t = track (index);

    if (t == nullptr || instrumentOn (index) == nullptr)
        return 0;

    beginChange();
    startSeconds = juce::jmax (0.0, startSeconds);
    length = juce::jmax (length, minClipSeconds);
    auto added = t->insertMIDIClip (trackName (index), { at (startSeconds), at (startSeconds + length) }, nullptr);
    return added != nullptr ? added->itemID.getRawID() : 0;
}

void Session::addNote (juce::uint64 id, int pitch, double startBeat, double lengthBeats, int velocity)
{
    if (auto* c = midiClip (id))
    {
        beginChange();
        c->getSequence().addNote (juce::jlimit (0, 127, pitch),
                                  te::BeatPosition::fromBeats (juce::jmax (0.0, startBeat) + c->getOffsetInBeats().inBeats()),
                                  te::BeatDuration::fromBeats (juce::jmax (0.0625, lengthBeats)),
                                  juce::jlimit (1, 127, velocity), 0, &edit->getUndoManager());
    }
}

void Session::changeNote (juce::uint64 id, juce::uint64 noteID, int pitch, double startBeat, double lengthBeats, int velocity)
{
    if (auto* c = midiClip (id))
        if (auto* n = noteIn (*c, noteID))
        {
            beginChange();
            auto* um = &edit->getUndoManager();
            n->setNoteNumber (juce::jlimit (0, 127, pitch), um);
            n->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, startBeat) + c->getOffsetInBeats().inBeats()),
                                  te::BeatDuration::fromBeats (juce::jmax (0.0625, lengthBeats)), um);
            n->setVelocity (juce::jlimit (1, 127, velocity), um);
        }
}

void Session::removeNote (juce::uint64 id, juce::uint64 noteID)
{
    if (auto* c = midiClip (id))
        if (auto* n = noteIn (*c, noteID))
        {
            beginChange();
            c->getSequence().removeNote (*n, &edit->getUndoManager());
        }
}

void Session::finishNoteRecording()
{
    recordingNotes = false;
    const auto end = positionSeconds();
    const auto notes = std::exchange (played, {});

    if (notes.empty())
        return;

    // El clip cubre compases enteros desde donde se empezo a grabar.
    const auto bar = beatSeconds() * 4.0;
    const auto start = std::floor (recordStart / bar + 0.001) * bar;
    const auto stop = std::ceil (juce::jmax (end, start + bar) / bar - 0.001) * bar;
    const auto id = createMidiClip (armedTrack(), start, stop - start);

    if (auto* c = midiClip (id))
        for (const auto& n : notes)
        {
            const auto from = juce::jmax (0.0, (n.start - start) / beatSeconds());
            const auto to = ((n.end < 0.0 ? end : n.end) - start) / beatSeconds();
            c->getSequence().addNote (n.pitch, te::BeatPosition::fromBeats (from),
                                      te::BeatDuration::fromBeats (juce::jmax (0.0625, to - from)),
                                      juce::jlimit (1, 127, n.velocity), 0, &edit->getUndoManager());
        }
}

juce::Result Session::importAudio (const juce::File& source, int trackIndex, double startSeconds)
{
    const te::AudioFile info (host.engine(), source);

    if (! source.existsAsFile() || ! info.isValid() || info.getLength() <= 0.0)
        return juce::Result::fail ("No se puede leer como audio: " + source.getFileName());

    auto* t = track (trackIndex);

    if (t == nullptr)
        return juce::Result::fail ("La pista no existe.");

    if (instrumentOn (trackIndex) != nullptr)
        return juce::Result::fail (juce::String::fromUTF8 ("Esa pista es de un instrumento. Marca con R una pista de audio."));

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
    const bool sameKind = (instrumentOn (newTrack) != nullptr) == (midiClip (id) != nullptr);

    if (sameKind && c->getClipTrack() != destination)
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
    // Las notas no tienen un archivo que limite la duracion.
    const auto sourceLength = midiClip (id) != nullptr
                                  ? 0.0
                                  : te::AudioFile (host.engine(), c->getSourceFileReference().getFile()).getLength();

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

    if (auto* original = midiClip (id))
    {
        auto* owner = dynamic_cast<te::AudioTrack*> (original->getClipTrack());

        if (auto copy = owner->insertMIDIClip (original->getName(), { at (start), at (start + length) }, nullptr))
        {
            copy->setPosition ({ { at (start), at (start + length) }, position.getOffset() });

            for (auto* n : original->getSequence().getNotes())
                copy->getSequence().addNote (*n, &edit->getUndoManager());
        }

        return;
    }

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

    // Una pista de instrumento no graba del microfono: se desconectan las entradas de audio.
    if (instrumentOn (armedTrack()) != nullptr)
    {
        for (auto* instance : edit->getAllInputDevices())
            for (const auto targetID : instance->getTargets())
                if (auto removed = instance->removeTarget (targetID, nullptr); removed.failed())
                    return removed;

        return juce::Result::ok();
    }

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

    if (instrumentOn (armedTrack()) != nullptr)
    {
        // Se graban las notas que se toquen; no necesita archivos ni proyecto guardado.
        recordStart = positionSeconds();
        play();
        played.clear();
        recordingNotes = true;
        return done (juce::Result::ok());
    }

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

bool Session::isRecording() const    { return recordingNotes || edit->getTransport().isRecording(); }

//==============================================================================
void Session::play()
{
    edit->getTransport().ensureContextAllocated();
    edit->getTransport().play (false);
}

void Session::pause()
{
    starting = false;

    if (recordingNotes)
        finishNoteRecording();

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

    const auto left = meter.getAndClearAudioLevel (0).dB, right = meter.getAndClearAudioLevel (1).dB;
    lastOutputDb = juce::jmax (left, right);
    return { left, right };
}
}
