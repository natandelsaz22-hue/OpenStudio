#pragma once

#include "ProjectService.h"

namespace openstudio
{
/** Un trozo de audio en la linea de tiempo. Tiempos en segundos. */
struct ClipInfo
{
    juce::uint64 id = 0;
    int track = 0;
    double start = 0.0, end = 0.0, offset = 0.0;   // offset: punto del archivo donde empieza
    juce::String name;
    juce::File file;
};

/** El proyecto abierto: pistas, clips, transporte y grabacion.
    Se usa solo desde el hilo de la interfaz. */
class Session
{
public:
    static constexpr float minVolumeDb = -60.0f;
    static constexpr float maxVolumeDb = 6.0f;
    static constexpr double minClipSeconds = 0.05;

    explicit Session (EngineHost&);
    ~Session();

    // Proyecto
    void newProject();
    juce::Result openProject (const juce::File&);
    /** Guarda y copia a la carpeta del proyecto los audios que esten fuera de ella. */
    juce::Result saveProject (const juce::File&);
    juce::File projectFile() const                 { return file; }   // vacio si no se ha guardado
    juce::File mediaFolder() const;                // carpeta de audios; vacio si no se ha guardado
    bool hasUnsavedChanges() const                 { return dirty; }

    // Pistas
    int numTracks() const;
    void addTrack();
    void removeTrack (int);                        // siempre queda al menos una
    juce::String trackName (int) const;
    void setTrackName (int, const juce::String&);
    bool trackMuted (int) const;
    void setTrackMuted (int, bool);
    bool trackSolo (int) const;
    void setTrackSolo (int, bool);
    float trackVolumeDb (int) const;
    void setTrackVolumeDb (int, float);
    int armedTrack() const;                        // pista en la que se graba
    void setArmedTrack (int);

    // Clips
    std::vector<ClipInfo> clips() const;
    juce::Result importAudio (const juce::File&, int track, double startSeconds);
    void moveClip (juce::uint64 id, double newStart, int newTrack);
    void trimClip (juce::uint64 id, double newStart, double newEnd);
    bool splitClip (juce::uint64 id, double atSeconds);
    void duplicateClip (juce::uint64 id);
    void deleteClip (juce::uint64 id);
    double lengthSeconds() const;                  // final del ultimo clip
    void undo();
    void redo();

    // Grabacion
    juce::StringArray inputNames();                // abre las entradas si hace falta
    void setInput (int index);                     // deja la entrada preparada
    int input() const                              { return inputIndex; }
    void setMonitoring (bool);
    bool monitoring() const                        { return monitor; }
    /** Requiere proyecto guardado. Puede tardar una fraccion de segundo si hay que
        preparar la entrada; `done` se llama cuando ha empezado o ha fallado. */
    void startRecording (std::function<void (juce::Result)> done = nullptr);
    bool isStartingRecording() const               { return starting; }
    bool isRecording() const;
    double recordingStartSeconds() const           { return recordStart; }

    // Transporte
    void play();
    void pause();                                  // tambien termina la grabacion
    void stop();                                   // para y vuelve al principio
    bool isPlaying() const;
    double positionSeconds() const;
    void setPositionSeconds (double);

    // Ajustes del proyecto
    double tempo() const;
    void setTempo (double bpm);                    // 20 a 300
    double beatSeconds() const                     { return 60.0 / tempo(); }
    bool metronome() const;
    void setMetronome (bool);
    float volumeDb() const;
    void setVolumeDb (float);

    /** Pico de salida desde la ultima llamada, en dB (izquierda, derecha). */
    std::pair<float, float> readOutputLevelsDb();

    te::Engine& engine()                           { return host.engine(); }

private:
    void adopt (std::unique_ptr<te::Edit>);
    te::AudioTrack* track (int) const;
    te::WaveAudioClip* clip (juce::uint64) const;
    void beginChange();
    void ensureInputsOpen();
    juce::Result armInput();
    void nameNewTracks();         // conecta la entrada con la pista armada
    void armQuietly();
    juce::Result beginRecording();

    EngineHost& host;
    ProjectService projects;
    te::LevelMeasurer::Client meter;               // debe destruirse despues de `edit`
    std::unique_ptr<te::Edit> edit;
    juce::File file;
    te::EditItemID armed;
    int inputIndex = 0;
    bool monitor = false;
    bool dirty = false, starting = false, inputsReady = false;
    double recordStart = 0.0;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Session)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Session)
};
}
