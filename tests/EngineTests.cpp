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

    /** Hace de tarjeta de sonido: entrega `inputLevel` por el microfono y devuelve el pico de la salida. */
    float render (Session& session, int blocks, float inputLevel = 0.0f)
    {
        auto& device = session.engine().getDeviceManager().getHostedAudioDeviceInterface();
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        float peak = 0.0f;
        static int phase = 0;

        for (int i = 0; i < blocks; ++i)
        {
            for (int n = 0; n < buffer.getNumSamples(); ++n, ++phase)
                for (int c = 0; c < 2; ++c)
                    buffer.setSample (c, n, inputLevel * (float) std::sin (phase * 0.0627));

            device.processBlock (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, buffer.getNumSamples()));
            juce::Thread::sleep (2);
            pump (1);
        }

        return peak;
    }

    /** Tarjeta de sonido simulada en su propio hilo y a velocidad real, como la de verdad.
        Hace falta para grabar: el motor espera al hilo de audio. */
    struct SoundCard : public juce::Thread
    {
        SoundCard (te::Engine& e, float level) : juce::Thread ("tarjeta"), engine (e), inputLevel (level)    { startThread(); }
        ~SoundCard() override    { stopThread (2000); }

        void run() override
        {
            auto& device = engine.getDeviceManager().getHostedAudioDeviceInterface();
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            int phase = 0;
            auto next = juce::Time::getMillisecondCounterHiRes();

            while (! threadShouldExit())
            {
                for (int n = 0; n < buffer.getNumSamples(); ++n, ++phase)
                    for (int c = 0; c < 2; ++c)
                        buffer.setSample (c, n, inputLevel * (float) std::sin (phase * 0.0627));

                device.processBlock (buffer, midi);
                peak = juce::jmax (peak.load(), buffer.getMagnitude (0, buffer.getNumSamples()));
                next += 1000.0 * 512 / 44100.0;
                wait (juce::jmax (1, (int) (next - juce::Time::getMillisecondCounterHiRes())));
            }
        }

        te::Engine& engine;
        const float inputLevel;
        std::atomic<float> peak { 0.0f };
    };

    const ClipInfo* find (const std::vector<ClipInfo>& clips, juce::uint64 id)
    {
        for (auto& c : clips)
            if (c.id == id)
                return &c;

        return nullptr;
    }

    bool near (double a, double b)    { return std::abs (a - b) < 0.01; }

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
        parameters.inputChannels = 2;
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
        check (! session.hasUnsavedChanges() && session.clips().empty() && session.numTracks() == 1 && session.trackName (0) == "Pista 1",
               "proyecto nuevo vacio y sin cambios");
        check (session.importAudio (dir.getChildFile ("no-existe.wav"), 0, 0.0).failed(), "audio inexistente rechazado");
        check (session.importAudio (tone, 0, 0.0).wasOk(), "importar audio");
        check (near (session.lengthSeconds(), 4.0) && session.hasUnsavedChanges(), "duracion y cambios pendientes");
        check (render (session, 20) < 0.001f, "parado: silencio");

        // ---- Edicion ----
        const auto id = session.clips().front().id;
        check (session.splitClip (id, 1.0) && session.clips().size() == 2, "dividir clip");
        auto list = session.clips();
        const auto second = list[0].id == id ? list[1].id : list[0].id;
        list = session.clips();
        check (find (list, second) != nullptr && near (find (list, second)->start, 1.0) && near (find (list, second)->offset, 1.0),
               "la segunda mitad empieza donde toca");

        session.addTrack();
        session.moveClip (second, 2.0, 1);
        list = session.clips();
        check (session.numTracks() == 2 && find (list, second)->track == 1 && near (find (list, second)->start, 2.0)
                   && near (find (list, second)->end, 5.0), "mover a otra pista");

        session.trimClip (second, 2.5, 4.0);
        list = session.clips();
        check (near (find (list, second)->start, 2.5) && near (find (list, second)->offset, 1.5) && near (find (list, second)->end, 4.0),
               "recortar los dos bordes");
        session.trimClip (second, -10.0, 100.0);
        list = session.clips();
        check (near (find (list, second)->start, 1.0) && near (find (list, second)->end, 5.0), "el recorte no pasa del archivo");

        session.duplicateClip (second);
        check (session.clips().size() == 3 && near (session.lengthSeconds(), 9.0), "duplicar");
        session.undo();
        check (session.clips().size() == 2, "deshacer");
        session.redo();
        check (session.clips().size() == 3, "rehacer");
        session.undo();
        session.deleteClip (second);
        check (session.clips().size() == 1, "borrar clip");
        session.undo();
        check (session.clips().size() == 2, "deshacer borrado");

        session.setTempo (97.0);
        list = session.clips();
        check (near (find (list, second)->start, 1.0), "cambiar el tempo no mueve el audio");

        // ---- Reproduccion ----
        session.play();
        pump (200);
        render (session, 20);
        const auto playing = render (session, 30);
        check (session.isPlaying() && playing > 0.2f, "reproducir: suena (pico " + juce::String (playing, 3) + ")");
        check (session.positionSeconds() > 0.1, "la posicion avanza");
        session.readOutputLevelsDb();
        render (session, 10);
        check (session.readOutputLevelsDb().first > -30.0f, "el medidor recibe senal");

        session.setTrackMuted (0, true);
        session.setTrackMuted (1, true);
        render (session, 30);
        check (render (session, 10) < 0.002f, "silenciar pistas");
        session.setTrackMuted (0, false);
        session.setTrackMuted (1, false);

        session.stop();
        pump (200);
        render (session, 40);
        check (! session.isPlaying() && session.positionSeconds() < 0.01 && render (session, 20) < 0.001f,
               "parar: silencio y vuelta al principio");

        // ---- Guardar ----
        auto refused = juce::Result::ok();
        session.startRecording ([&refused] (juce::Result r) { refused = r; });
        check (refused.failed() && ! session.isRecording(), "no graba sin proyecto guardado");
        session.setMetronome (false);
        session.setVolumeDb (-6.0f);
        session.setTrackName (1, "Voz");
        session.setTrackVolumeDb (1, -3.0f);
        const auto project = dir.getChildFile ("cancion.openstudio");
        check (session.saveProject (project).wasOk() && ! session.hasUnsavedChanges(), "guardar");
        const auto media = session.mediaFolder();
        check (media.getChildFile ("tono.wav").existsAsFile() && session.clips().front().file.isAChildOf (media),
               "el audio se copia a la carpeta del proyecto");

        // ---- Grabacion ----
        const auto inputs = session.inputNames();
        check (inputs.size() > 0, "hay entradas: " + inputs.joinIntoString (", "));
        session.setArmedTrack (1);
        session.setPositionSeconds (6.0);
        const auto before = session.clips().size();
        {
            SoundCard card (host.engine(), 0.4f);
            pump (200);
            card.peak = 0.0f;

            // Peor caso: grabar justo despues de cambiar de pista, sin dejar tiempo al motor.
            session.setArmedTrack (0);
            session.setArmedTrack (1);
            auto started = juce::Result::fail ("sin respuesta");
            session.startRecording ([&started] (juce::Result r) { started = r; });
            pump (600);
            check (started.wasOk() && session.isRecording(), "empezar a grabar " + started.getErrorMessage());
            pump (1500);
            check (card.peak < 0.01f, "sin monitorizar no se oye la entrada");
            session.pause();
            pump (300);
        }

        list = session.clips();
        check (list.size() == before + 1, "la grabacion crea un clip");

        const ClipInfo* take = nullptr;

        for (auto& c : list)
            if (c.track == 1 && c.start > 5.0)
                take = &c;

        check (take != nullptr && take->file.isAChildOf (media) && take->end - take->start > 0.5
                   && take->end - take->start > 1.2 && std::abs (take->start - 6.0) < 0.2,
               "el clip esta en la pista armada y en la carpeta del proyecto");

        if (take != nullptr)
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (take->file));
            juce::AudioBuffer<float> recorded (1, reader != nullptr ? (int) reader->lengthInSamples : 0);

            if (reader != nullptr)
                reader->read (&recorded, 0, recorded.getNumSamples(), 0, true, false);

            const auto level = recorded.getNumSamples() > 0 ? recorded.getMagnitude (0, recorded.getNumSamples()) : 0.0f;
            check (level > 0.3f && level < 0.5f, "el archivo grabado contiene la senal (pico " + juce::String (level, 3) + ")");
        }

        // ---- Segunda toma seguida (entrada ya preparada) ----
        {
            SoundCard card (host.engine(), 0.4f);
            pump (200);
            session.setPositionSeconds (10.0);
            const auto count2 = session.clips().size();
            session.startRecording();
            pump (1500);
            session.pause();
            pump (300);
            double longest = 0.0;

            for (auto& c : session.clips())
                if (c.start > 9.0)
                    longest = juce::jmax (longest, c.end - c.start);

            check (session.clips().size() == count2 + 1 && longest > 1.0,
                   "segunda toma completa (" + juce::String (longest, 2) + " s)");
        }

        // ---- Abrir (tambien tras mover la carpeta entera) ----
        check (session.saveProject (project).wasOk(), "guardar con la grabacion");
        const auto count = session.clips().size();
        session.newProject();
        check (session.clips().empty() && session.numTracks() == 1, "nuevo proyecto limpio");

        const auto moved = dir.getChildFile ("movido");
        moved.createDirectory();
        project.moveFileTo (moved.getChildFile (project.getFileName()));
        // En Windows la carpeta no se puede mover mientras quede abierto algun audio de dentro.
        bool mediaMoved = false;

        for (int attempt = 0; attempt < 50 && ! mediaMoved; ++attempt)
        {
            mediaMoved = media.moveFileTo (moved.getChildFile (media.getFileName()));

            if (! mediaMoved)
                pump (100);
        }

        check (mediaMoved, "los audios del proyecto cerrado quedan libres para moverlos");
        tone.deleteFile();

        const auto reopened = session.openProject (moved.getChildFile (project.getFileName()));
        check (reopened.wasOk(), "abrir tras mover la carpeta " + reopened.getErrorMessage());
        check (session.clips().size() == count && session.numTracks() == 2 && session.trackName (1) == "Voz"
                   && std::abs (session.trackVolumeDb (1) + 3.0f) < 0.1f && near (session.tempo(), 97.0)
                   && std::abs (session.volumeDb() + 6.0f) < 0.1f && ! session.hasUnsavedChanges(),
               "pistas, clips y ajustes recuperados");

        session.newProject();
        session.setMetronome (true);
        session.play();
        pump (200);
        const auto click = render (session, 150);
        check (click > 0.05f, "metronomo: suena sin audio (pico " + juce::String (click, 3) + ")");
        session.stop();

        session.openProject (moved.getChildFile (project.getFileName()));
        session.mediaFolder().deleteRecursively();
        check (session.openProject (moved.getChildFile (project.getFileName())).failed(), "avisa si faltan audios");
    }
}

void testInstruments (EngineHost& host)
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("OpenStudioTestsMidi");
    dir.deleteRecursively();
    dir.createDirectory();
    const auto project = dir.getChildFile ("notas.openstudio");

    Session session (host);
    session.setTempo (120.0);
    session.addInstrumentTrack (InstrumentPlugin::electricPiano);
    check (session.numTracks() == 2 && session.trackInstrument (0) < 0 && session.trackInstrument (1) == 0
               && session.armedTrack() == 1, "pista de instrumento creada y armada");
    check (session.trackName (1) == juce::String::fromUTF8 ("Piano eléctrico"), "la pista toma el nombre del instrumento");

    // ---- Notas ----
    check (session.createMidiClip (0, 0.0, 2.0) == 0, "no hay clips de notas en pistas de audio");
    const auto id = session.createMidiClip (1, 0.0, 2.0);
    check (id != 0, "crear clip de notas");
    session.addNote (id, 60, 0.0, 1.0, 100);
    session.addNote (id, 64, 2.0, 1.0, 100);

    auto midi = [&session] (juce::uint64 clipID) -> ClipInfo
    {
        for (auto& c : session.clips())
            if (c.id == clipID)
                return c;
        return {};
    };

    check (midi (id).midi && midi (id).notes.size() == 2 && midi (id).notes[1].pitch == 64, "agregar notas");
    session.changeNote (id, midi (id).notes[0].id, 67, 0.5, 0.5, 80);
    check (midi (id).notes[0].pitch == 67 && near (midi (id).notes[0].start, 0.5) && midi (id).notes[0].velocity == 80, "cambiar una nota");
    session.removeNote (id, midi (id).notes[0].id);
    check (midi (id).notes.size() == 1, "borrar una nota");
    session.undo();
    check (midi (id).notes.size() == 2, "deshacer el borrado de la nota");

    session.moveClip (id, 0.0, 0);
    check (midi (id).track == 1, "las notas no pasan a una pista de audio");

    session.duplicateClip (id);
    check (session.clips().size() == 2 && session.clips()[1].notes.size() == 2 && near (session.clips()[1].start, 2.0), "duplicar clip de notas");
    check (session.splitClip (id, 1.0) && session.clips().size() == 3 && midi (id).notes.size() == 1, "dividir clip de notas");
    session.undo();
    check (session.clips().size() == 2 && midi (id).notes.size() == 2, "deshacer la division");

    session.setTempo (60.0);
    check (near (midi (id).end - midi (id).start, 4.0) && midi (id).notes.size() == 2, "las notas siguen al tempo");
    session.setTempo (120.0);

    // ---- Sonido ----
    session.setPositionSeconds (0.0);
    session.play();
    pump (300);
    auto peak = render (session, 200);
    check (peak > 0.05f, "las notas suenan (pico " + juce::String (peak, 3) + ")");
    session.stop();
    pump (200);
    render (session, 300);
    peak = render (session, 40);
    check (peak < 0.001f, "parado: silencio (pico " + juce::String (peak, 4) + ")");

    for (int k = 0; k < InstrumentPlugin::numKinds; ++k)
    {
        session.setTrackInstrument (1, (InstrumentPlugin::Kind) k);
        pump (200);
        render (session, 20);
        const int note = k == InstrumentPlugin::drums ? 36 : 57;
        session.playNote (1, note);
        peak = render (session, 80);
        session.releaseNote (1, note);
        render (session, 250);
        const auto after = render (session, 20);
        check (peak > 0.03f && after < 0.002f, "tocar en directo: " + InstrumentPlugin::names()[k]
                                                   + " (pico " + juce::String (peak, 3) + ", despues " + juce::String (after, 4) + ")");
    }

    session.setTrackInstrument (1, InstrumentPlugin::bass);

    // ---- Grabar notas (no hace falta guardar antes) ----
    {
        SoundCard card (session.engine(), 0.0f);
        session.setPositionSeconds (4.0);
        juce::Result started = juce::Result::fail ("sin respuesta");
        session.startRecording ([&started] (juce::Result r) { started = r; });
        check (started.wasOk() && session.isRecording(), "empezar a grabar notas " + started.getErrorMessage());
        pump (400);
        session.playNote (1, 40, 90);
        pump (500);
        session.releaseNote (1, 40);
        pump (200);
        session.playNote (1, 43, 90);           // sigue pulsada al parar
        pump (300);
        session.pause();
    }

    const auto recorded = session.clips().back();
    check (! session.isRecording() && recorded.midi && recorded.notes.size() == 2 && near (recorded.start, 4.0)
               && recorded.notes[0].pitch == 40 && recorded.notes[0].start > 0.3 && recorded.notes[0].length > 0.6
               && recorded.notes[1].length > 0.3,
           "las notas tocadas quedan en un clip (" + juce::String ((int) recorded.notes.size()) + " notas)");

    // ---- Guardar y abrir ----
    const auto count = session.clips().size();
    check (session.saveProject (project).wasOk(), "guardar proyecto con notas");
    session.newProject();
    const auto reopened = session.openProject (project);
    check (reopened.wasOk() && session.trackInstrument (1) == InstrumentPlugin::bass && session.clips().size() == count
               && session.clips()[0].notes.size() == 2, "abrir: instrumento y notas recuperados " + reopened.getErrorMessage());

    pump (200);
    session.setArmedTrack (1);
    session.playNote (1, 45);
    peak = render (session, 80);
    session.releaseNote (1, 45);
    check (peak > 0.03f, "el instrumento abierto suena (pico " + juce::String (peak, 3) + ")");

    session.removeTrack (1);
    session.undo();
    check (session.numTracks() == 2 && session.trackInstrument (1) == InstrumentPlugin::bass, "recuperar una pista borrada");

    session.newProject();
    dir.deleteRecursively();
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
    testInstruments (host);

    return failures == 0 ? 0 : 1;
}
