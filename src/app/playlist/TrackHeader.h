#pragma once

#include "Session.h"
#include "../shell/Theme.h"

namespace openstudio
{
/** Controles de una pista: nombre, silenciar, solo, grabar aqui, instrumento, volumen y borrar. */
class TrackHeader : public juce::Component
{
public:
    TrackHeader (Session&, int trackIndex);

    std::function<void()> onDelete;
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Session& session;
    const int index;
    juce::Label name;
    juce::TextButton mute { "M" }, solo { "S" }, arm { "R" }, remove { "X" };
    juce::Slider volume;
    juce::ComboBox instrument;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TrackHeader)
};
}
