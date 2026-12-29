#include "MainWindow.h"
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

        window = std::make_unique<MainWindow>();
    }

    void shutdown() override              { window.reset(); }
    void systemRequestedQuit() override   { quit(); }

private:
    std::unique_ptr<MainWindow> window;
};
}

START_JUCE_APPLICATION (openstudio::Application)
