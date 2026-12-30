#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace openstudio
{
namespace te = tracktion;

/** Instrumentos propios de OpenStudio. El sonido se calcula al vuelo: no usa archivos,
    asi que un proyecto suena igual en cualquier ordenador. */
class InstrumentPlugin : public te::Plugin
{
public:
    enum Kind { electricPiano, bass, lead, pad, drums, numKinds };

    static juce::StringArray names();

    /** Notas que suenan en la bateria, de aguda a grave, y su nombre. */
    static const std::vector<std::pair<int, const char*>>& drumNotes();

    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "OpenStudio"; }

    explicit InstrumentPlugin (te::PluginCreationInfo);
    ~InstrumentPlugin() override;

    Kind kind() const;
    void setKind (Kind);

    juce::String getName() const override               { return names()[(int) kind()]; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool isSynth() override                             { return true; }
    bool takesMidiInput() override                      { return true; }
    bool takesAudioInput() override                     { return false; }
    bool producesAudioWhenNoAudioInput() override       { return true; }
    bool noTail() override                              { return false; }
    double getTailLength() const override               { return 2.0; }
    int getNumOutputChannelsGivenInputs (int) override  { return 2; }
    BusLayout getBusses() const override                { return BusLayout::singleStereoInOut(); }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override;
    void reset() override;
    void midiPanic() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

private:
    struct Voice
    {
        bool active = false, held = false;
        int note = 0;
        float velocity = 0.0f;
        double time = 0.0, releasedAt = 0.0;      // segundos desde que empezo
        double phase[3] {};
        float filter = 0.0f, lastNoise = 0.0f;
        juce::uint32 age = 0;
    };

    void noteOn (int note, float velocity);
    void noteOff (int note);
    void silence();
    float render (Voice&, int kind);

    static constexpr int numVoices = 32;
    std::array<Voice, numVoices> voices;
    juce::uint32 counter = 0;
    double rate = 44100.0;
    juce::Random random;
    std::atomic<bool> panic { false };
    juce::CachedValue<int> instrument;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentPlugin)
};
}
