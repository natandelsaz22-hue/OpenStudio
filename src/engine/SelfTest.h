#pragma once

#include "EngineHost.h"

namespace openstudio
{
/** Autocomprobacion del motor, sin tarjeta de sonido:
    crea un proyecto con un tono, lo guarda, lo vuelve a abrir, lo exporta a WAV
    y mide el audio resultante. Anota cada paso en `log`. */
bool runSelfTest (EngineHost& host, juce::StringArray& log);
}
