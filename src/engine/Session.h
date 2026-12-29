#pragma once

#include "ProjectService.h"

namespace openstudio
{
/** El proyecto abierto y sus controles: reproducir, tempo, volumen, audio.
    Se usa solo desde el hilo de la interfaz. */
class Session
{
public:
    static constexpr float minVolumeDb = -60.0f;
    static constexpr float maxVolumeDb = 6.0f;

    explicit Session (EngineHost&);
    ~Session();

    // Proyecto
    void newProject();
    juce::Result openProject (const juce::File&);
    juce::Result saveProject (const juce::File&);
    juce::File projectFile() const                 { return file; }   // vacio si no se ha guardado
    bool hasUnsavedChanges() const                 { return dirty; }

    // Audio importado (una sola pista hasta la Fase 3)
    juce::Result importAudio (const juce::File&);  // sustituye el audio anterior
    juce::File audioFile() const;                  // vacio si no hay audio
    double audioLengthSeconds() const;

    // Transporte
    void play();
    void pause();
    void stop();                                   // para y vuelve al principio
    bool isPlaying() const;
    double positionSeconds() const;
    void setPositionSeconds (double);

    // Ajustes del proyecto
    double tempo() const;
    void setTempo (double bpm);                    // 20 a 300
    bool metronome() const;
    void setMetronome (bool);
    float volumeDb() const;
    void setVolumeDb (float);

    /** Pico de salida desde la ultima llamada, en dB (izquierda, derecha). */
    std::pair<float, float> readOutputLevelsDb();

    te::Engine& engine()                           { return host.engine(); }

private:
    void adopt (std::unique_ptr<te::Edit>);
    te::Clip* audioClip() const;

    EngineHost& host;
    ProjectService projects;
    te::LevelMeasurer::Client meter;               // debe destruirse despues de `edit`
    std::unique_ptr<te::Edit> edit;
    juce::File file;
    bool dirty = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Session)
};
}
