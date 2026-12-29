#include "ProjectService.h"
#include "SelfTest.h"
#include "Session.h"

#include <iostream>

using namespace openstudio;

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "OK    " : "FALLO ") << what << std::endl;
        if (! ok) ++failures;
    }

    void pump (int ms)    { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    /** Hace de tarjeta de sonido: pide bloques al motor y devuelve el pico de la salida. */
    float render (Session& session, int blocks)
    {
        auto& device = session.engine().getDeviceManager().getHostedAudioDeviceInterface();
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        float peak = 0.0f;

        for (int i = 0; i < blocks; ++i)
        {
            buffer.clear();
            device.processBlock (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, buffer.getNumSamples()));
            juce::Thread::sleep (2);
            pump (1);
        }

        return peak;
    }

    bool writeTone (const juce::File& file)
    {
        juce::AudioBuffer<float> buffer (2, 44100 * 4);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c)
                buffer.setSample (c, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / 44100.0));

        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                        .withSampleRate (44100.0)
                                                                        .withNumChannels (2)
                                                                        .withBitsPerSample (24));

        return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    }

    void testProjectErrors (EngineHost& host)
    {
        // Los errores al abrir deben comunicarse, nunca dar un proyecto vacio.
        ProjectService projects (host);
        const juce::TemporaryFile broken (".openstudio");
        auto result = juce::Result::ok();

        check (projects.open (broken.getFile(), result) == nullptr && result.failed(), "archivo inexistente rechazado");

        broken.getFile().replaceWithText ("esto no es un proyecto");
        result = juce::Result::ok();
        check (projects.open (broken.getFile(), result) == nullptr && result.failed(), "archivo danado rechazado");
    }

    void testSession (EngineHost& host)
    {
        auto& device = host.engine().getDeviceManager().getHostedAudioDeviceInterface();
        te::HostedAudioDeviceInterface::Parameters parameters;
        parameters.inputChannels = 0;
        device.initialise (parameters);
        device.prepareToPlay (44100.0, 512);
        host.engine().getDeviceManager().dispatchPendingUpdates();

        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                             .getNonexistentChildFile ("OpenStudioTests", "");
        dir.createDirectory();
        const juce::ScopeGuard cleanUp { [dir] { dir.deleteRecursively(); } };

        const auto tone = dir.getChildFile ("tono.wav");
        check (writeTone (tone), "tono de prueba creado");

        Session session (host);
        check (! session.hasUnsavedChanges() && session.audioFile() == juce::File(), "proyecto nuevo vacio y sin cambios");
        check (session.importAudio (dir.getChildFile ("no-existe.wav")).failed(), "audio inexistente rechazado");
        check (session.importAudio (tone).wasOk(), "importar audio");
        check (std::abs (session.audioLengthSeconds() - 4.0) < 0.01 && session.hasUnsavedChanges(), "duracion y cambios pendientes");
        check (render (session, 20) < 0.001f, "parado: silencio");

        session.play();
        pump (200);
        render (session, 40);
        const auto playing = render (session, 40);
        check (session.isPlaying() && playing > 0.2f, "reproducir: suena (pico " + juce::String (playing, 3) + ")");
        check (session.positionSeconds() > 0.2, "la posicion avanza");

        session.readOutputLevelsDb();
        render (session, 10);
        check (session.readOutputLevelsDb().first > -30.0f, "el medidor recibe senal");

        session.setVolumeDb (Session::minVolumeDb);
        render (session, 40);
        check (render (session, 20) < 0.002f, "volumen al minimo: silencio");
        session.setVolumeDb (0.0f);

        session.stop();
        pump (200);
        render (session, 40);
        check (! session.isPlaying() && session.positionSeconds() < 0.01 && render (session, 20) < 0.001f,
               "parar: silencio y vuelta al principio");

        session.setTempo (97.0);
        session.setMetronome (true);
        session.setVolumeDb (-6.0f);
        const auto project = dir.getChildFile ("cancion.openstudio");
        check (session.saveProject (project).wasOk() && ! session.hasUnsavedChanges(), "guardar");

        session.newProject();
        check (session.audioFile() == juce::File() && ! session.metronome(), "nuevo proyecto limpio");
        check (session.openProject (project).wasOk(), "abrir");
        check (session.audioFile() == tone && std::abs (session.tempo() - 97.0) < 0.01 && session.metronome()
                   && std::abs (session.volumeDb() + 6.0f) < 0.1f && ! session.hasUnsavedChanges(),
               "audio, tempo, metronomo y volumen recuperados");

        session.newProject();
        session.setMetronome (true);
        session.play();
        pump (200);
        const auto click = render (session, 150);
        check (click > 0.05f, "metronomo: suena sin audio (pico " + juce::String (click, 3) + ")");
        session.stop();

        check (session.openProject (project).wasOk() && tone.deleteFile(), "preparar audio perdido");
        check (session.openProject (project).failed(), "avisa si falta el audio");
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceRuntime;
    EngineHost host (false);

    juce::StringArray log;
    const bool selfTest = runSelfTest (host, log);
    std::cout << log.joinIntoString ("\n") << std::endl;
    check (selfTest, "autocomprobacion completa");

    testProjectErrors (host);
    testSession (host);

    return failures == 0 ? 0 : 1;
}
