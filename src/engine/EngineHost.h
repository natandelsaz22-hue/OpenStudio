#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace openstudio
{
namespace te = tracktion;

/** Dueño del motor de audio. Debe crearse uno solo por programa. */
class EngineHost
{
public:
    /** openAudioDevice = false permite trabajar sin tarjeta de sonido (pruebas y CI). */
    explicit EngineHost (bool openAudioDevice);

    te::Engine& engine() noexcept    { return tracktionEngine; }

private:
    te::Engine tracktionEngine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EngineHost)
};
}
