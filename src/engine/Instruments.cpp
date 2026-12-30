#include "Instruments.h"

namespace openstudio
{
const char* InstrumentPlugin::xmlTypeName = "openstudioInstrument";

namespace
{
    const juce::Identifier instrumentID ("instrument");
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    // Suaviza los saltos de las ondas de sierra y cuadrada para que no chirrien (PolyBLEP).
    double blep (double t, double step)
    {
        if (t < step)        { t /= step;              return t + t - t * t - 1.0; }
        if (t > 1.0 - step)  { t = (t - 1.0) / step;   return t * t + t + t + 1.0; }
        return 0.0;
    }

    double advance (double& phase, double step)
    {
        const auto current = phase;
        phase += step;
        phase -= std::floor (phase);
        return current;
    }

    double saw (double& phase, double step)
    {
        const auto t = advance (phase, step);
        return 2.0 * t - 1.0 - blep (t, step);
    }

    double square (double& phase, double step)
    {
        const auto t = advance (phase, step);
        return (t < 0.5 ? 1.0 : -1.0) + blep (t, step) - blep (std::fmod (t + 0.5, 1.0), step);
    }

    double sine (double& phase, double step)    { return std::sin (twoPi * advance (phase, step)); }
}

juce::StringArray InstrumentPlugin::names()
{
    return { juce::String::fromUTF8 ("Piano eléctrico"), "Bajo", "Sinte solista",
             juce::String::fromUTF8 ("Colchón (pad)"), juce::String::fromUTF8 ("Batería") };
}

const std::vector<std::pair<int, const char*>>& InstrumentPlugin::drumNotes()
{
    static const std::vector<std::pair<int, const char*>> list
    {
        { 49, "Platillo" }, { 46, "Charles ab." }, { 42, "Charles" }, { 48, "Tom agudo" },
        { 45, "Tom grave" }, { 39, "Palmada" }, { 38, "Caja" }, { 36, "Bombo" }
    };
    return list;
}

InstrumentPlugin::InstrumentPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    instrument.referTo (state, instrumentID, getUndoManager(), 0);
}

InstrumentPlugin::~InstrumentPlugin()                   { notifyListenersOfDeletion(); }

InstrumentPlugin::Kind InstrumentPlugin::kind() const   { return (Kind) juce::jlimit (0, numKinds - 1, instrument.get()); }

void InstrumentPlugin::setKind (Kind k)
{
    instrument = (int) k;
    panic = true;
}

void InstrumentPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    rate = info.sampleRate;
    silence();
}

void InstrumentPlugin::deinitialise()     {}
void InstrumentPlugin::reset()            { panic = true; }
void InstrumentPlugin::midiPanic()        { panic = true; }

void InstrumentPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    if (v.hasProperty (instrumentID))
        instrument = (int) v[instrumentID];
}

void InstrumentPlugin::silence()
{
    for (auto& v : voices)
        v = {};
}

void InstrumentPlugin::noteOn (int note, float velocity)
{
    Voice* chosen = &voices[0];

    for (auto& v : voices)
    {
        if (! v.active) { chosen = &v; break; }
        if (v.age < chosen->age) chosen = &v;       // si no queda ninguna, la mas antigua
    }

    *chosen = {};
    chosen->active = chosen->held = true;
    chosen->note = note;
    chosen->velocity = velocity;
    chosen->age = ++counter;
}

void InstrumentPlugin::noteOff (int note)
{
    for (auto& v : voices)
        if (v.active && v.held && v.note == note)
        {
            v.held = false;
            v.releasedAt = v.time;
        }
}

float InstrumentPlugin::render (Voice& v, int type)
{
    const auto t = v.time;
    const auto dt = 1.0 / rate;
    v.time += dt;

    if (type == drums)
    {
        // La bateria ignora cuanto dura la nota: cada golpe se apaga solo.
        const auto white = random.nextFloat() * 2.0f - 1.0f;
        const auto bright = (white - v.lastNoise) * 0.5f;       // ruido sin graves
        v.lastNoise = white;
        double out = 0.0, length = 0.5;

        switch (v.note)
        {
            case 36: out = sine (v.phase[0], (45.0 + 110.0 * std::exp (-t * 30.0)) * dt) * std::exp (-t * 8.0); break;
            case 38: out = sine (v.phase[0], 185.0 * dt) * std::exp (-t * 18.0) * 0.5 + white * std::exp (-t * 16.0) * 0.6; break;
            case 39: out = bright * std::exp (-(t < 0.03 ? std::fmod (t, 0.01) * 250.0 : (t - 0.03) * 18.0)) * 1.2; break;
            case 42: out = bright * std::exp (-t * 55.0) * 0.8; length = 0.15; break;
            case 46: out = bright * std::exp (-t * 9.0) * 0.7; break;
            case 45: out = sine (v.phase[0], (90.0 + 40.0 * std::exp (-t * 20.0)) * dt) * std::exp (-t * 9.0); break;
            case 48: out = sine (v.phase[0], (140.0 + 60.0 * std::exp (-t * 20.0)) * dt) * std::exp (-t * 10.0); break;
            case 49: out = bright * std::exp (-t * 3.0) * 0.7; length = 1.6; break;
            default: length = 0.0; break;
        }

        if (t >= length)
            v.active = false;

        return (float) out * v.velocity * 0.8f;
    }

    const auto step = juce::MidiMessage::getMidiNoteInHertz (v.note) * dt;
    double out = 0.0, attack = 0.005, release = 0.2;
    float cutoff = 1.0f;

    switch (type)
    {
        case electricPiano:
        {
            // FM: una onda modula a otra; el brillo se apaga antes que el sonido.
            const auto mod = sine (v.phase[1], step) * (0.4 + 2.2 * v.velocity * std::exp (-t * 4.0));
            out = std::sin (twoPi * advance (v.phase[0], step) + mod) * std::exp (-t * 1.3) * 0.8;
            release = 0.15;
            break;
        }
        case bass:
            out = (saw (v.phase[0], step) * 0.6 + sine (v.phase[1], step * 0.5) * 0.7) * (0.6 + 0.4 * std::exp (-t * 6.0));
            cutoff = (float) (0.04 + 0.2 * std::exp (-t * 8.0));
            release = 0.08;
            break;
        case lead:
        {
            const auto vibrato = 1.0 + 0.004 * std::sin (twoPi * 5.5 * t) * juce::jmin (1.0, t * 2.0);
            out = (square (v.phase[0], step * vibrato) + saw (v.phase[1], step * vibrato * 1.004)) * 0.3;
            cutoff = 0.45f;
            release = 0.12;
            break;
        }
        default:
            out = (saw (v.phase[0], step) + saw (v.phase[1], step * 1.007) + saw (v.phase[2], step * 0.993)) * 0.22;
            cutoff = 0.12f;
            attack = 0.35;
            release = 0.8;
            break;
    }

    auto envelope = juce::jmin (1.0, t / attack);

    if (! v.held)
    {
        // Se apaga desde el volumen que tenia al soltar la tecla.
        const auto gone = v.time - v.releasedAt;
        envelope = juce::jmin (1.0, v.releasedAt / attack) * juce::jmax (0.0, 1.0 - gone / release);

        if (gone >= release)
            v.active = false;
    }

    v.filter += cutoff * ((float) out - v.filter);
    return v.filter * (float) envelope * v.velocity * 0.45f;
}

void InstrumentPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (panic.exchange (false))
        silence();

    auto* midi = fc.bufferForMidiMessages;

    if (midi != nullptr && midi->isAllNotesOff)
        for (auto& v : voices)
            if (v.active && v.held)
            {
                v.held = false;
                v.releasedAt = v.time;
            }

    if (fc.destBuffer == nullptr)
        return;

    const auto type = (int) kind();
    const auto total = fc.bufferNumSamples;
    auto& buffer = *fc.destBuffer;
    auto next = midi != nullptr ? midi->begin() : nullptr;

    for (int i = 0; i < total; ++i)
    {
        if (midi != nullptr)
            for (; next != midi->end(); ++next)
            {
                // Un tiempo redondeado al final del bloque no se debe perder.
                const auto at = juce::jlimit (0, total - 1, juce::roundToInt (next->getTimeStamp() * rate));

                if (at > i)
                    break;

                if (next->isNoteOn())        noteOn (next->getNoteNumber(), next->getFloatVelocity());
                else if (next->isNoteOff())  noteOff (next->getNoteNumber());
            }

        float sample = 0.0f;

        for (auto& v : voices)
            if (v.active)
                sample += render (v, type);

        sample = std::tanh (sample);                     // evita que un acorde sature

        for (int c = 0; c < buffer.getNumChannels(); ++c)
            buffer.setSample (c, fc.bufferStartSample + i, sample);
    }
}
}
