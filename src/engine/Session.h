#pragma once

#include "Effects.h"
#include "Instruments.h"
#include "ProjectService.h"

namespace openstudio
{
enum class VocalPreset { clear, urban, soft };
juce::StringArray vocalPresetNames();

/** Una nota de un clip MIDI. Tiempos en pulsos desde el principio del clip. */
struct NoteInfo
{
    juce::uint64 id = 0;
    int pitch = 60;
    double start = 0.0, length = 1.0;
    int velocity = 100;
};

/** Un trozo de audio o de notas en la linea de tiempo. Tiempos en segundos. */
struct ClipInfo
{
    juce::uint64 id = 0;
    int track = 0;
    double start = 0.0, end = 0.0, offset = 0.0;   // offset: punto del archivo donde empieza
    juce::String name;
    juce::File file;
    bool midi = false;
    std::vector<NoteInfo> notes;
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

    // Mezclador. En los efectos, el canal -1 es la salida general.
    static constexpr int masterChannel = -1;
    float trackPan (int) const;                    // -1 izquierda, 1 derecha
    void setTrackPan (int, float);
    float readTrackLevelDb (int);                  // pico desde la ultima llamada
    int numEffects (int channel) const;
    EffectType effectType (int channel, int index) const;
    void addEffect (int channel, EffectType);
    void removeEffect (int channel, int index);
    bool effectEnabled (int channel, int index) const;
    void setEffectEnabled (int channel, int index, bool);
    float effectValue (int channel, int index, int param) const;
    /** newStep = false une el cambio con el anterior (mientras se arrastra un control). */
    void setEffectValue (int channel, int index, int param, float, bool newStep = true);
    /** Sustituye los efectos de la pista por una cadena pensada para voz. */
    void applyVocalPreset (int track, VocalPreset);

    // Instrumentos (una pista con instrumento solo admite clips de notas)
    int trackInstrument (int) const;               // -1 si es una pista de audio
    void addInstrumentTrack (InstrumentPlugin::Kind);
    void setTrackInstrument (int, InstrumentPlugin::Kind);
    /** Toca una nota en una pista de instrumento. Se graba si se esta grabando en ella. */
    void playNote (int track, int pitch, int velocity = 100);
    void releaseNote (int track, int pitch);
    /** Escucha los teclados MIDI conectados: tocan en la pista marcada con R. */
    void connectMidiKeyboards();

    // Notas
    juce::uint64 createMidiClip (int track, double startSeconds, double lengthSeconds);
    void addNote (juce::uint64 clip, int pitch, double startBeat, double lengthBeats, int velocity);
    void changeNote (juce::uint64 clip, juce::uint64 note, int pitch, double startBeat, double lengthBeats, int velocity);
    void removeNote (juce::uint64 clip, juce::uint64 note);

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
    /** El mayor de los dos picos de la ultima lectura (no consume el nivel). */
    float lastOutputLevelDb() const                { return lastOutputDb; }

    te::Engine& engine()                           { return host.engine(); }

private:
    void adopt (std::unique_ptr<te::Edit>);
    te::AudioTrack* track (int) const;
    te::Clip* clip (juce::uint64) const;
    te::MidiClip* midiClip (juce::uint64) const;
    te::MidiNote* noteIn (te::MidiClip&, juce::uint64) const;
    InstrumentPlugin* instrumentOn (int) const;
    te::PluginList* pluginsOf (int channel) const;
    std::vector<EffectPlugin*> effectsOn (int channel) const;
    EffectPlugin* effectAt (int channel, int index) const;
    void insertEffect (int channel, EffectType, const std::vector<float>& values);
    void finishNoteRecording();
    void beginChange();
    void ensureInputsOpen();
    juce::Result armInput();
    void nameNewTracks();         // conecta la entrada con la pista armada
    void armQuietly();
    juce::Result beginRecording();

    EngineHost& host;
    ProjectService projects;
    te::LevelMeasurer::Client meter;               // debe destruirse despues de `edit`
    std::map<juce::uint64, std::unique_ptr<te::LevelMeasurer::Client>> trackMeters;   // tambien antes de `edit`
    std::unique_ptr<te::Edit> edit;
    juce::File file;
    te::EditItemID armed;
    int inputIndex = 0;
    bool monitor = false;
    bool dirty = false, starting = false, inputsReady = false;
    double recordStart = 0.0;
    float lastOutputDb = -100.0f;

    struct Played { int pitch, velocity; double start, end; };     // end < 0: tecla aun pulsada
    std::vector<Played> played;
    bool recordingNotes = false;

    struct MidiKeyboards;
    std::unique_ptr<MidiKeyboards> keyboards;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Session)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Session)
};
}
