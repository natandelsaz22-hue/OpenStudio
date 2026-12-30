#pragma once

#include <juce_dsp/juce_dsp.h>
#include <tracktion_engine/tracktion_engine.h>

namespace openstudio
{
namespace te = tracktion;

enum class EffectType { equaliser, compressor, gate, lowCut, reverb, echo, pitch, numTypes };

/** Un control de un efecto, tal como se muestra en el mezclador. */
struct EffectParam
{
    juce::String name, suffix;
    float min = 0.0f, max = 1.0f, initial = 0.0f, step = 0.1f;
    juce::StringArray choices;          // si no esta vacio, es una lista (min = 0)
};

juce::StringArray effectNames();
const std::vector<EffectParam>& effectParams (EffectType);

constexpr int maxEffectParams = 3;
using EffectValues = std::array<float, maxEffectParams>;

/** El sonido de un efecto, separado del motor para poder probarlo. Siempre en estereo. */
class EffectProcessor
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (EffectType, const EffectValues&, float* left, float* right, int numSamples);

    static double latencySeconds (EffectType, double sampleRate);
    /** Nota (con decimales, 69 = La 440) detectada por el afinador; -1 si no hay tono. */
    float detectedNote() const          { return detected; }

private:
    void equalise (const EffectValues&, float*, float*, int);
    void compress (const EffectValues&, float*, float*, int);
    void gateNoise (const EffectValues&, float*, float*, int);
    void cutLows (const EffectValues&, float*, float*, int);
    void reverberate (const EffectValues&, float*, float*, int);
    void repeat (const EffectValues&, float*, float*, int);
    void tune (const EffectValues&, float*, float*, int);
    void detectPitch();

    static constexpr int pitchDelay = 800;           // muestras de retardo del afinador
    static constexpr int ringSize = 4096, analysisSize = 1024, maxLag = 320, hop = 256;

    double rate = 44100.0;
    juce::IIRFilter filters[2][3];
    float envelope = 0.0f, gateGain = 1.0f;
    juce::Reverb reverb;
    juce::AudioBuffer<float> echoLine;
    int echoPosition = 0;

    // Afinador
    std::vector<float> ring[2], analysis;           // analysis: mono a mitad de frecuencia
    int write = 0, analysisWrite = 0, sinceHop = 0;
    bool halfSample = false;
    float halfSum = 0.0f;
    double delay = pitchDelay, oldDelay = pitchDelay;
    int fade = 0, fadeLength = 0;
    float detected = -1.0f, period = 0.0f, correction = 0.0f, wanted = 0.0f;
};

/** Un efecto colocado en una pista o en la salida general. */
class EffectPlugin : public te::Plugin
{
public:
    static const char* xmlTypeName;
    static const char* getPluginName()                  { return "OpenStudio efecto"; }

    explicit EffectPlugin (te::PluginCreationInfo);
    ~EffectPlugin() override;

    EffectType type() const;
    void setType (EffectType);                           // tambien pone los valores iniciales
    float value (int param) const;
    void setValue (int param, float);

    juce::String getName() const override               { return effectNames()[(int) type()]; }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool producesAudioWhenNoAudioInput() override       { return true; }    // colas de eco y reverb
    bool noTail() override                              { return false; }
    double getTailLength() const override               { return 4.0; }
    double getLatencySeconds() override                 { return EffectProcessor::latencySeconds (type(), rate); }
    int getNumOutputChannelsGivenInputs (int) override  { return 2; }
    BusLayout getBusses() const override                { return BusLayout::singleStereoInOut(); }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override;
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

private:
    EffectProcessor processor;
    double rate = 44100.0;
    std::atomic<bool> clear { false };
    juce::CachedValue<int> kind;
    juce::CachedValue<float> values[maxEffectParams];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EffectPlugin)
};
}
