#include "SelfTest.h"
#include "ProjectService.h"

namespace openstudio
{
namespace
{
    constexpr double sampleRate = 44100.0;
    constexpr int numSamples = 44100;           // 1 segundo
    constexpr float toneLevel = 0.5f;

    bool writeTone (const juce::File& file)
    {
        juce::AudioBuffer<float> buffer (2, numSamples);

        for (int i = 0; i < numSamples; ++i)
        {
            const auto v = toneLevel * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sampleRate);
            buffer.setSample (0, i, v);
            buffer.setSample (1, i, v);
        }

        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

        if (stream == nullptr)
            return false;

        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions()
                                                                        .withSampleRate (sampleRate)
                                                                        .withNumChannels (2)
                                                                        .withBitsPerSample (24));

        return writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, numSamples);
    }

    float peakOf (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr || reader->lengthInSamples <= 0)
            return 0.0f;

        juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
        return buffer.getMagnitude (0, buffer.getNumSamples());
    }
}

bool runSelfTest (EngineHost& host, juce::StringArray& log)
{
    auto step = [&log] (bool ok, const juce::String& what)
    {
        log.add ((ok ? "OK    " : "FALLO ") + what);
        return ok;
    };

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getNonexistentChildFile ("OpenStudioSelfTest", "");

    if (! step (dir.createDirectory().wasOk(), "carpeta temporal"))
        return false;

    const juce::ScopeGuard cleanUp { [dir] { dir.deleteRecursively(); } };

    const auto tone = dir.getChildFile ("tono.wav");
    const auto projectFile = dir.getChildFile (juce::String ("prueba") + ProjectService::fileExtension);
    const auto mix = dir.getChildFile ("mezcla.wav");

    if (! step (writeTone (tone), "generar tono WAV"))
        return false;

    ProjectService projects (host);

    {
        auto edit = projects.createProject (projectFile);
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit).getFirst();

        const te::ClipPosition position { { te::TimePosition(), te::TimeDuration::fromSeconds (1.0) },
                                          te::TimeDuration() };

        if (! step (track != nullptr && track->insertWaveClip ("tono", tone, position, false) != nullptr,
                    "crear pista y clip"))
            return false;

        if (! step (projects.save (*edit, projectFile).wasOk(), "guardar proyecto"))
            return false;
    }

    auto result = juce::Result::ok();
    auto edit = projects.open (projectFile, result);

    if (! step (edit != nullptr && result.wasOk(), "abrir proyecto"))
        return false;

    int clips = 0;

    for (auto* track : te::getAudioTracks (*edit))
        clips += track->getClips().size();

    if (! step (clips == 1, "el clip sigue en el proyecto"))
        return false;

    if (! step (te::Renderer::renderToFile (*edit, mix, false), "exportar mezcla a WAV"))
        return false;

    const auto peak = peakOf (mix);
    return step (peak > 0.3f && peak < 0.75f, "nivel del audio exportado (pico " + juce::String (peak, 3) + ")");
}
}
