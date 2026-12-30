#include "Effects.h"

namespace openstudio
{
const char* EffectPlugin::xmlTypeName = "openstudioEffect";

namespace
{
    const juce::Identifier kindID ("effect");
    const juce::Identifier valueIDs[] { "value1", "value2", "value3" };

    juce::String text (const char* utf8)    { return juce::String::fromUTF8 (utf8); }
}

juce::StringArray effectNames()
{
    return { "Ecualizador", "Compresor", "Puerta de ruido", "Cortar graves", "Reverb", "Eco", "Afinador de voz" };
}

const std::vector<EffectParam>& effectParams (EffectType type)
{
    static const std::vector<EffectParam> all[]
    {
        { { "Graves", " dB", -12, 12, 0 }, { "Medios", " dB", -12, 12, 0 }, { "Agudos", " dB", -12, 12, 0 } },
        { { "Umbral", " dB", -40, 0, -18 }, { text ("Compresión"), " a 1", 1, 10, 3 }, { "Ganancia", " dB", 0, 18, 4 } },
        { { "Umbral", " dB", -70, -20, -45 } },
        { { "Frecuencia", " Hz", 30, 300, 90, 1 } },
        { { text ("Tamaño"), " %", 0, 100, 45, 1 }, { "Cantidad", " %", 0, 100, 25, 1 } },
        { { "Tiempo", " ms", 50, 1000, 375, 1 }, { "Repeticiones", " %", 0, 85, 35, 1 }, { "Cantidad", " %", 0, 100, 25, 1 } },
        { { "Tonalidad", {}, 0, 11, 0, 1, { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" } },
          { "Escala", {}, 0, 2, 0, 1, { text ("Cromática"), "Mayor", "Menor" } },
          { "Suavidad", " ms", 0, 200, 20, 1 } },
    };

    return all[juce::jlimit (0, (int) EffectType::numTypes - 1, (int) type)];
}

//==============================================================================
void EffectProcessor::prepare (double sampleRate)
{
    rate = sampleRate;
    echoLine.setSize (2, (int) (rate * 1.1) + 1);
    reverb.setSampleRate (rate);

    for (auto& r : ring)
        r.assign (ringSize, 0.0f);

    analysis.assign (analysisSize, 0.0f);
    reset();
}

void EffectProcessor::reset()
{
    for (auto& channel : filters)
        for (auto& f : channel)
            f.reset();

    envelope = 0.0f;
    gateGain = 1.0f;
    reverb.reset();
    echoLine.clear();
    echoPosition = 0;

    for (auto& r : ring)
        std::fill (r.begin(), r.end(), 0.0f);

    std::fill (analysis.begin(), analysis.end(), 0.0f);
    write = analysisWrite = sinceHop = fade = 0;
    halfSample = false;
    delay = oldDelay = pitchDelay;
    detected = -1.0f;
    period = correction = wanted = 0.0f;
}

double EffectProcessor::latencySeconds (EffectType type, double sampleRate)
{
    return type == EffectType::pitch && sampleRate > 0.0 ? pitchDelay / sampleRate : 0.0;
}

void EffectProcessor::process (EffectType type, const EffectValues& p, float* left, float* right, int n)
{
    switch (type)
    {
        case EffectType::equaliser:     equalise (p, left, right, n); break;
        case EffectType::compressor:    compress (p, left, right, n); break;
        case EffectType::gate:          gateNoise (p, left, right, n); break;
        case EffectType::lowCut:        cutLows (p, left, right, n); break;
        case EffectType::reverb:        reverberate (p, left, right, n); break;
        case EffectType::echo:          repeat (p, left, right, n); break;
        case EffectType::pitch:         tune (p, left, right, n); break;
        case EffectType::numTypes:      break;
    }
}

void EffectProcessor::equalise (const EffectValues& p, float* left, float* right, int n)
{
    const juce::IIRCoefficients bands[]
    {
        juce::IIRCoefficients::makeLowShelf (rate, 180.0, 0.7, juce::Decibels::decibelsToGain (p[0])),
        juce::IIRCoefficients::makePeakFilter (rate, 1200.0, 0.8, juce::Decibels::decibelsToGain (p[1])),
        juce::IIRCoefficients::makeHighShelf (rate, 5000.0, 0.7, juce::Decibels::decibelsToGain (p[2])),
    };

    float* channels[] { left, right };

    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < 3; ++b)
        {
            filters[c][b].setCoefficients (bands[b]);
            filters[c][b].processSamples (channels[c], n);
        }
}

void EffectProcessor::cutLows (const EffectValues& p, float* left, float* right, int n)
{
    float* channels[] { left, right };

    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < 2; ++b)         // dos en serie: corte mas firme
        {
            filters[c][b].setCoefficients (juce::IIRCoefficients::makeHighPass (rate, p[0]));
            filters[c][b].processSamples (channels[c], n);
        }
}

void EffectProcessor::compress (const EffectValues& p, float* left, float* right, int n)
{
    const auto attack = std::exp (-1.0f / (float) (0.008 * rate));
    const auto release = std::exp (-1.0f / (float) (0.12 * rate));
    const auto slope = 1.0f - 1.0f / juce::jmax (1.0f, p[1]);
    const auto makeup = juce::Decibels::decibelsToGain (p[2]);

    for (int i = 0; i < n; ++i)
    {
        const auto level = juce::jmax (std::abs (left[i]), std::abs (right[i]));
        envelope = level + (level > envelope ? attack : release) * (envelope - level);
        const auto over = juce::Decibels::gainToDecibels (envelope) - p[0];
        const auto gain = (over > 0.0f ? juce::Decibels::decibelsToGain (-over * slope) : 1.0f) * makeup;
        left[i] *= gain;
        right[i] *= gain;
    }
}

void EffectProcessor::gateNoise (const EffectValues& p, float* left, float* right, int n)
{
    const auto threshold = juce::Decibels::decibelsToGain (p[0]);
    const auto release = std::exp (-1.0f / (float) (0.08 * rate));
    const auto opening = (float) (1.0 / (0.002 * rate));
    const auto closing = (float) (1.0 / (0.08 * rate));

    for (int i = 0; i < n; ++i)
    {
        const auto level = juce::jmax (std::abs (left[i]), std::abs (right[i]));
        envelope = juce::jmax (level, envelope * release);
        gateGain = envelope >= threshold ? juce::jmin (1.0f, gateGain + opening)
                                         : juce::jmax (0.0f, gateGain - closing);
        left[i] *= gateGain;
        right[i] *= gateGain;
    }
}

void EffectProcessor::reverberate (const EffectValues& p, float* left, float* right, int n)
{
    const auto wet = p[1] * 0.01f;
    juce::Reverb::Parameters settings;
    settings.roomSize = p[0] * 0.01f;
    settings.damping = 0.5f;
    settings.width = 1.0f;
    settings.wetLevel = wet * 0.5f;
    settings.dryLevel = 0.5f * (1.0f - wet * 0.5f);      // juce::Reverb multiplica el directo por 2
    reverb.setParameters (settings);
    reverb.processStereo (left, right, n);
}

void EffectProcessor::repeat (const EffectValues& p, float* left, float* right, int n)
{
    const auto size = echoLine.getNumSamples();
    const auto distance = juce::jlimit (1, size - 1, (int) (p[0] * 0.001 * rate));
    const auto feedback = juce::jlimit (0.0f, 0.85f, p[1] * 0.01f);
    const auto wet = p[2] * 0.01f;
    float* channels[] { left, right };

    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 2; ++c)
        {
            const auto delayed = echoLine.getSample (c, (echoPosition + size - distance) % size);
            echoLine.setSample (c, echoPosition, channels[c][i] + delayed * feedback);
            channels[c][i] += delayed * wet;
        }

        echoPosition = (echoPosition + 1) % size;
    }
}

//==============================================================================
// Afinador: mide el periodo de la voz (metodo YIN) y la lee un poco mas rapido o mas lento.
// Cuando la lectura se adelanta o atrasa demasiado, salta un periodo exacto, que no se nota.

void EffectProcessor::detectPitch()
{
    const auto halfRate = rate * 0.5;
    const int shortest = (int) (halfRate / 1000.0), longest = juce::jmin (maxLag, (int) (halfRate / 70.0));
    const int window = analysisSize - longest;
    std::array<float, analysisSize> data;

    for (int i = 0; i < analysisSize; ++i)
        data[(size_t) i] = analysis[(size_t) ((analysisWrite + i) % analysisSize)];

    float energy = 0.0f;

    for (auto v : data)
        energy += v * v;

    detected = -1.0f;

    if (energy / analysisSize < 1.0e-6f)        // casi silencio (-60 dB)
        return;

    std::array<float, maxLag + 1> difference;
    difference[0] = 1.0f;
    float sum = 0.0f;

    for (int lag = 1; lag <= longest; ++lag)
    {
        float d = 0.0f;

        for (int i = 0; i < window; ++i)
        {
            const auto e = data[(size_t) i] - data[(size_t) (i + lag)];
            d += e * e;
        }

        sum += d;
        difference[(size_t) lag] = sum > 0.0f ? d * (float) lag / sum : 1.0f;
    }

    for (int lag = juce::jmax (2, shortest); lag < longest; ++lag)
        if (difference[(size_t) lag] < 0.15f)
        {
            while (lag + 1 < longest && difference[(size_t) lag + 1] < difference[(size_t) lag])
                ++lag;

            const auto a = difference[(size_t) lag - 1], b = difference[(size_t) lag], c = difference[(size_t) lag + 1];
            const auto curve = a - 2.0f * b + c;
            const auto exact = (float) lag + (curve > 0.0f ? 0.5f * (a - c) / curve : 0.0f);
            period = exact * 2.0f;                              // en muestras de la frecuencia real
            detected = 69.0f + 12.0f * std::log2 ((float) halfRate / exact / 440.0f);
            return;
        }
}

void EffectProcessor::tune (const EffectValues& p, float* left, float* right, int n)
{
    static constexpr bool major[] { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };
    static constexpr bool minor[] { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
    const auto key = juce::roundToInt (p[0]);
    const auto scale = juce::roundToInt (p[1]);
    const auto smoothing = p[2] <= 0.0f ? 1.0f : 1.0f - std::exp (-1.0f / (float) (p[2] * 0.001 * rate));
    float* channels[] { left, right };

    auto allowed = [&] (int note)
    {
        const auto degree = ((note - key) % 12 + 12) % 12;
        return scale == 1 ? major[degree] : scale == 2 ? minor[degree] : true;
    };

    auto read = [this] (int channel, double back)
    {
        auto position = (double) write - back;

        while (position < 0.0)
            position += ringSize;

        const auto i = (int) position;
        const auto f = (float) (position - i);
        const auto& r = ring[channel];
        return r[(size_t) (i % ringSize)] * (1.0f - f) + r[(size_t) ((i + 1) % ringSize)] * f;
    };

    for (int i = 0; i < n; ++i)
    {
        ring[0][(size_t) write] = left[i];
        ring[1][(size_t) write] = right[i];

        // Analisis en mono y a la mitad de muestras: suficiente para una voz y mucho mas ligero.
        const auto mono = 0.5f * (left[i] + right[i]);

        if (halfSample)
        {
            analysis[(size_t) analysisWrite] = 0.5f * (halfSum + mono);
            analysisWrite = (analysisWrite + 1) % analysisSize;
        }

        halfSum = mono;
        halfSample = ! halfSample;

        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            detectPitch();
            wanted = 0.0f;

            if (detected >= 0.0f)
                for (int offset = 0; offset < 6; ++offset)          // la nota permitida mas cercana
                {
                    const auto below = (int) std::floor (detected) - offset;
                    const auto above = (int) std::floor (detected) + 1 + offset;
                    const bool down = allowed (below), up = allowed (above);

                    if (down || up)
                    {
                        const auto target = down && (! up || detected - (float) below <= (float) above - detected) ? below : above;
                        wanted = (float) target - detected;
                        break;
                    }
                }
        }

        correction += smoothing * (wanted - correction);
        const auto ratio = std::pow (2.0, (double) correction / 12.0);
        delay += 1.0 - ratio;

        if (fade > 0)
            oldDelay += 1.0 - ratio;

        const auto step = detected >= 0.0f && period > 0.0f ? (double) period : 400.0;

        if (fade == 0 && std::abs (delay - pitchDelay) > step * 0.5 + 1.0)
        {
            oldDelay = delay;
            delay += delay < pitchDelay ? step : -step;
            fade = fadeLength = juce::jlimit (32, 512, (int) (step * 0.5));
        }

        delay = juce::jlimit (2.0, (double) ringSize - 4.0, delay);

        for (int c = 0; c < 2; ++c)
        {
            auto out = read (c, delay);

            if (fade > 0)
            {
                const auto old = (float) fade / (float) fadeLength;
                out = out * (1.0f - old) + read (c, juce::jlimit (2.0, (double) ringSize - 4.0, oldDelay)) * old;
            }

            channels[c][i] = out;
        }

        if (fade > 0)
            --fade;

        write = (write + 1) % ringSize;
    }
}

//==============================================================================
EffectPlugin::EffectPlugin (te::PluginCreationInfo info) : te::Plugin (info)
{
    kind.referTo (state, kindID, getUndoManager(), 0);

    for (int i = 0; i < maxEffectParams; ++i)
        values[i].referTo (state, valueIDs[i], getUndoManager(), 0.0f);
}

EffectPlugin::~EffectPlugin()               { notifyListenersOfDeletion(); }

EffectType EffectPlugin::type() const       { return (EffectType) juce::jlimit (0, (int) EffectType::numTypes - 1, kind.get()); }

void EffectPlugin::setType (EffectType newType)
{
    kind = (int) newType;
    const auto& params = effectParams (newType);

    for (int i = 0; i < maxEffectParams; ++i)
        values[i] = i < (int) params.size() ? params[(size_t) i].initial : 0.0f;

    clear = true;
}

float EffectPlugin::value (int i) const     { return juce::isPositiveAndBelow (i, maxEffectParams) ? values[i].get() : 0.0f; }

void EffectPlugin::setValue (int i, float v)
{
    const auto& params = effectParams (type());

    if (juce::isPositiveAndBelow (i, (int) params.size()))
        values[i] = juce::jlimit (params[(size_t) i].min, params[(size_t) i].max, v);
}

void EffectPlugin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    if (v.hasProperty (kindID))
        kind = (int) v[kindID];

    for (int i = 0; i < maxEffectParams; ++i)
        if (v.hasProperty (valueIDs[i]))
            values[i] = (float) v[valueIDs[i]];
}

void EffectPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    rate = info.sampleRate;
    processor.prepare (rate);
}

void EffectPlugin::deinitialise()   {}
void EffectPlugin::reset()          { clear = true; }

void EffectPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.destBuffer->getNumChannels() == 0)
        return;

    if (clear.exchange (false))
        processor.reset();

    const juce::ScopedNoDenormals noDenormals;
    auto& buffer = *fc.destBuffer;
    auto* left = buffer.getWritePointer (0, fc.bufferStartSample);
    auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, fc.bufferStartSample) : nullptr;
    const EffectValues current { values[0].get(), values[1].get(), values[2].get() };

    if (right != nullptr)
        return processor.process (type(), current, left, right, fc.bufferNumSamples);

    // Pista mono: se procesa una copia para no aplicar el efecto dos veces sobre lo mismo.
    float copy[512];

    for (int done = 0; done < fc.bufferNumSamples; done += 512)
    {
        const auto count = juce::jmin (512, fc.bufferNumSamples - done);
        juce::FloatVectorOperations::copy (copy, left + done, count);
        processor.process (type(), current, left + done, copy, count);
    }
}
}
