#include "EngineHost.h"

namespace openstudio
{
namespace
{
    struct Behaviour : public te::EngineBehaviour
    {
        explicit Behaviour (bool open) : openDevice (open) {}

        bool autoInitialiseDeviceManager() override    { return openDevice; }
        bool shouldOpenAudioInputByDefault() override  { return openDevice; }

        const bool openDevice;
    };
}

EngineHost::EngineHost (bool openAudioDevice)
    : tracktionEngine ("OpenStudio",
                       std::make_unique<te::UIBehaviour>(),
                       std::make_unique<Behaviour> (openAudioDevice))
{
}
}
