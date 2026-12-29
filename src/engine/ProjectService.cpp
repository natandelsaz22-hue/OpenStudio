#include "ProjectService.h"

namespace openstudio
{
std::unique_ptr<te::Edit> ProjectService::createProject (const juce::File& file)
{
    return te::createEmptyEdit (host.engine(), file);
}

juce::Result ProjectService::save (te::Edit& edit, const juce::File& file)
{
    if (auto r = file.getParentDirectory().createDirectory(); r.failed())
        return r;

    if (! te::EditFileOperations (edit).writeToFile (file, false))
        return juce::Result::fail ("No se pudo guardar: " + file.getFullPathName());

    return juce::Result::ok();
}

std::unique_ptr<te::Edit> ProjectService::open (const juce::File& file, juce::Result& result)
{
    // Se comprueba antes de cargar para no tratar un archivo dañado como proyecto vacio.
    auto xml = juce::parseXML (file);

    if (xml == nullptr || ! xml->hasTagName ("EDIT"))
    {
        result = juce::Result::fail ("No es un proyecto de OpenStudio: " + file.getFullPathName());
        return {};
    }

    result = juce::Result::ok();
    return te::loadEditFromFile (host.engine(), file);
}
}
