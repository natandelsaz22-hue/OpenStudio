#include "ProjectService.h"
#include "SelfTest.h"

#include <iostream>

using namespace openstudio;

int main()
{
    juce::ScopedJuceInitialiser_GUI juceRuntime;
    EngineHost host (false);
    int failures = 0;

    auto check = [&failures] (bool ok, const char* what)
    {
        std::cout << (ok ? "OK    " : "FALLO ") << what << std::endl;
        if (! ok) ++failures;
    };

    juce::StringArray log;
    const bool selfTest = runSelfTest (host, log);
    std::cout << log.joinIntoString ("\n") << std::endl;
    check (selfTest, "autocomprobacion completa");

    // Los errores al abrir deben comunicarse, nunca dar un proyecto vacio.
    ProjectService projects (host);
    const juce::TemporaryFile broken (".openstudio");
    auto result = juce::Result::ok();

    check (projects.open (broken.getFile(), result) == nullptr && result.failed(), "archivo inexistente rechazado");

    broken.getFile().replaceWithText ("esto no es un proyecto");
    result = juce::Result::ok();
    check (projects.open (broken.getFile(), result) == nullptr && result.failed(), "archivo danado rechazado");

    return failures == 0 ? 0 : 1;
}
