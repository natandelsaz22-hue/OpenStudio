#include "shell/MainWindow.h"
#include "SelfTest.h"

namespace openstudio
{
class Application : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override      { return "OpenStudio"; }
    const juce::String getApplicationVersion() override   { return OPENSTUDIO_VERSION; }
    bool moreThanOneInstanceAllowed() override            { return true; }

    void initialise (const juce::String&) override
    {
        const auto args = getCommandLineParameterArray();

        // OpenStudio.exe --self-test <informe.txt> : comprueba el motor y sale (lo usa la compilacion automatica).
        if (args.size() > 0 && args[0] == "--self-test")
        {
            EngineHost host (false);
            juce::StringArray log;
            const bool ok = runSelfTest (host, log);

            if (args.size() > 1)
                juce::File::getCurrentWorkingDirectory()
                    .getChildFile (args[1].unquoted())
                    .replaceWithText (log.joinIntoString ("\n") + "\n");

            setApplicationReturnValue (ok ? 0 : 1);
            quit();
            return;
        }

        useSpanishTexts();
        host = std::make_unique<EngineHost> (true);
        session = std::make_unique<Session> (*host);
        window = std::make_unique<MainWindow> (*session);

        // Permite abrir un proyecto pasando su ruta.
        if (args.size() > 0)
            if (const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (args[0].unquoted()); file.existsAsFile())
                window->content().open (file);
    }

    void shutdown() override
    {
        window.reset();
        session.reset();
        host.reset();
    }

    void systemRequestedQuit() override
    {
        if (window == nullptr)
            return quit();

        window->content().confirmDiscard ([] { quit(); });
    }

private:
    // Traduce los textos propios de JUCE (ventana de ajustes de audio).
    static void useSpanishTexts()
    {
        const char* table =
            "language: Spanish\n"
            "\"Audio device type:\" = \"Controlador:\"\n"
            "\"Device:\" = \"Dispositivo:\"\n"
            "\"Output:\" = \"Salida:\"\n"
            "\"Test\" = \"Probar\"\n"
            "\"Sample rate:\" = \"Frecuencia:\"\n"
            "\"Audio buffer size:\" = \"Búfer:\"\n"
            "\"Active output channels:\" = \"Canales de salida:\"\n"
            "\"Control Panel\" = \"Panel de control\"\n"
            "\"Reset Device\" = \"Reiniciar\"\n"
            "\"<< none >>\" = \"<< ninguno >>\"\n";

        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (juce::String::fromUTF8 (table), false));
    }

    std::unique_ptr<EngineHost> host;
    std::unique_ptr<Session> session;
    std::unique_ptr<MainWindow> window;
};
}

START_JUCE_APPLICATION (openstudio::Application)
