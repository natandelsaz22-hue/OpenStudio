#pragma once

#include "EngineHost.h"

namespace openstudio
{
/** Crear, guardar y abrir proyectos (.openstudio). */
class ProjectService
{
public:
    static constexpr const char* fileExtension = ".openstudio";

    explicit ProjectService (EngineHost& h) : host (h) {}

    /** Proyecto vacio. No escribe nada en disco hasta llamar a save(). */
    std::unique_ptr<te::Edit> createProject (const juce::File& file);

    /** Guarda en el archivo indicado. El resultado explica el motivo si falla. */
    juce::Result save (te::Edit& edit, const juce::File& file);

    /** Devuelve nullptr y rellena `result` si el archivo no existe o no es un proyecto. */
    std::unique_ptr<te::Edit> open (const juce::File& file, juce::Result& result);

private:
    EngineHost& host;
};
}
