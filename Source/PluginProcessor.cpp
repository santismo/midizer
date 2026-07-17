#include "PluginProcessor.h"
#include "MidiExport.h"
#include "PluginEditor.h"

#include <cmath>

MidizerAudioProcessor::MidizerAudioProcessor()
    : juce::AudioProcessor(BusesProperties())
{
    setLatencySamples(0);
}

void MidizerAudioProcessor::prepareToPlay(double sampleRate, int)
{
    hostSampleRate.store(sampleRate > 0.0 ? sampleRate : 44100.0);
    setLatencySamples(0);
}

CaptureTransport MidizerAudioProcessor::readTransport() const
{
    CaptureTransport result;
    if (auto* playHead = getPlayHead())
        if (const auto position = playHead->getPosition())
        {
            result.valid = true;
            result.playing = position->getIsPlaying();
            result.ppq = position->getPpqPosition().orFallback(0.0);
            result.bpm = position->getBpm().orFallback(120.0);

            if (const auto signature = position->getTimeSignature())
            {
                result.numerator = signature->numerator;
                result.denominator = signature->denominator;
            }

            const auto beatsPerBar = static_cast<double>(result.numerator) * 4.0
                                     / static_cast<double>(std::max(1, result.denominator));
            result.barStartPpq = position->getPpqPositionOfLastBarStart()
                                     .orFallback(std::floor(result.ppq / beatsPerBar) * beatsPerBar);
            result.barCount = position->getBarCount().orFallback(-1);
        }
    return result;
}

template <typename SampleType>
void MidizerAudioProcessor::process(juce::AudioBuffer<SampleType>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    capture.processBlock(midi, readTransport(), hostSampleRate.load(), buffer.getNumSamples());
    // Midizer is intentionally transparent: the incoming MIDI buffer is never altered.
}

void MidizerAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    process(buffer, midi);
}

void MidizerAudioProcessor::processBlock(juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi)
{
    process(buffer, midi);
}

juce::AudioProcessorEditor* MidizerAudioProcessor::createEditor()
{
    return new MidizerAudioProcessorEditor(*this);
}

juce::File MidizerAudioProcessor::createTemporaryMidiFile(juce::String& error) const
{
    const auto take = capture.snapshot();
    if (! take.valid)
    {
        error = "Stop playback first; no completed capture is ready.";
        return {};
    }

    auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getChildFile("Midizer Captures");
    auto destination = folder.getNonexistentChildFile(MidiExport::suggestedFileName(take)
                                                        .upToLastOccurrenceOf(".mid", false, false),
                                                      ".mid", false);
    if (! MidiExport::writeFile(take, destination, error))
        return {};
    return destination;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MidizerAudioProcessor();
}
