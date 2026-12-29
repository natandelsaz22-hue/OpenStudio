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
    edit = std::move (next);

    if (edit != nullptr)
        edit->ensureNumberOfAudioTracks (1);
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

    if (const auto audio = audioFile(); audio != juce::File() && ! audio.existsAsFile())
        return juce::Result::fail ("Proyecto abierto, pero falta el audio: " + audio.getFullPathName());

    return juce::Result::ok();
}

juce::Result Session::saveProject (const juce::File& target)
{
    const auto result = projects.save (*edit, target);

    if (result.wasOk())
    {
        file = target;
        edit->editFileRetriever = [target] { return target; };
        dirty = false;
    }

    return result;
}

te::Clip* Session::audioClip() const
{
    if (auto* track = te::getAudioTracks (*edit).getFirst())
        if (! track->getClips().isEmpty())
            return track->getClips().getFirst();

    return nullptr;
}

juce::Result Session::importAudio (const juce::File& source)
{
    const te::AudioFile info (host.engine(), source);

    if (! source.existsAsFile() || ! info.isValid() || info.getLength() <= 0.0)
        return juce::Result::fail ("No se puede leer como audio: " + source.getFileName());

    stop();

    if (auto* old = audioClip())
        old->removeFromParent();

    const te::ClipPosition position { { te::TimePosition(), te::TimeDuration::fromSeconds (info.getLength()) },
                                      te::TimeDuration() };

    auto clip = te::getAudioTracks (*edit).getFirst()->insertWaveClip (source.getFileNameWithoutExtension(),
                                                                       source, position, false);
    if (clip == nullptr)
        return juce::Result::fail ("No se pudo añadir el audio.");

    // Ruta completa: asi el proyecto encuentra el audio aunque se guarde en otra carpeta.
    clip->getSourceFileReference().setToFile (source, te::SourceFileReference::PathStyle::alwaysAbsolute, false);
    dirty = true;
    return juce::Result::ok();
}

juce::File Session::audioFile() const
{
    if (auto* clip = audioClip())
        return clip->getSourceFileReference().getFile();

    return {};
}

double Session::audioLengthSeconds() const
{
    if (auto* clip = audioClip())
        return clip->getPosition().getEnd().inSeconds();

    return 0.0;
}

void Session::play()
{
    edit->getTransport().ensureContextAllocated();
    edit->getTransport().play (false);
}

void Session::pause()            { edit->getTransport().stop (false, false); }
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
    edit->getTransport().setPosition (te::TimePosition::fromSeconds (juce::jmax (0.0, seconds)));
}

double Session::tempo() const
{
    return edit->tempoSequence.getTempo (0)->getBpm();
}

void Session::setTempo (double bpm)
{
    bpm = juce::jlimit (20.0, 300.0, bpm);

    if (std::abs (bpm - tempo()) < 0.001)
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
