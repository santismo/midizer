#include "MidiExport.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
double toTicks(double ppq, double originPpq)
{
    return std::max(0.0, (ppq - originPpq) * MidiExport::ticksPerQuarterNote);
}

double tempoAtPpq(const MidiCaptureTake& take, double ppq)
{
    double tempo = 120.0;
    double latestPointPpq = -std::numeric_limits<double>::infinity();

    // Timeline points are normally chronological, but select by position so
    // a host transport re-lock cannot make compensation depend on insertion
    // order.
    for (const auto& point : take.timeline)
    {
        if (! std::isfinite(point.ppq) || ! std::isfinite(point.bpm)
            || point.bpm <= 0.0 || point.ppq > ppq || point.ppq < latestPointPpq)
            continue;

        tempo = point.bpm;
        latestPointPpq = point.ppq;
    }

    return tempo;
}

double logicDragImportCompensationSamples(const MidiCaptureTake& take, double ppq)
{
    constexpr double baselineSamples = MidiExport::captureTimingCompensationSamples;
    constexpr double calibratedSampleRate = 44100.0;
    constexpr double measuredInterceptSamples = 328.5844647623114;
    constexpr double measuredSamplesPerBpm = 0.01931312660773235;

    // These values are fitted from raw 30,720-PPQ Midizer files captured in
    // Logic at 44.1 kHz. They compensate Logic's drag-import path itself:
    // 329.3 samples at 38 BPM, 330.3 at 88 BPM, and 331.8 at 165 BPM.
    if (std::abs(take.hostSampleRate - calibratedSampleRate) > 1.0)
        return baselineSamples;

    const auto bpm = tempoAtPpq(take, ppq);
    return measuredInterceptSamples + measuredSamplesPerBpm * bpm;
}

double compensationTicks(const MidiCaptureTake& take, double ppq)
{
    const auto sampleRate = take.hostSampleRate > 0.0 && std::isfinite(take.hostSampleRate)
                              ? take.hostSampleRate
                              : 44100.0;
    const auto bpm = tempoAtPpq(take, ppq);
    return logicDragImportCompensationSamples(take, ppq) * bpm
           * MidiExport::ticksPerQuarterNote / (60.0 * sampleRate);
}

double toCompensatedEventTicks(const MidiCaptureTake& take, double ppq)
{
    return std::max(0.0, toTicks(ppq, take.originPpq) - compensationTicks(take, ppq));
}

int tempoMicrosecondsPerQuarter(double bpm)
{
    return juce::roundToInt(60000000.0 / juce::jlimit(1.0, 999.0, bpm));
}
}

juce::MidiFile MidiExport::createFile(const MidiCaptureTake& take, juce::String trackName)
{
    juce::MidiFile file;
    file.setTicksPerQuarterNote(ticksPerQuarterNote);
    juce::MidiMessageSequence track;

    auto name = juce::MidiMessage::textMetaEvent(3, trackName);
    name.setTimeStamp(0.0);
    track.addEvent(name);

    if (take.timeline.empty())
    {
        auto tempo = juce::MidiMessage::tempoMetaEvent(tempoMicrosecondsPerQuarter(120.0));
        tempo.setTimeStamp(0.0);
        track.addEvent(tempo);
        auto signature = juce::MidiMessage::timeSignatureMetaEvent(4, 4);
        signature.setTimeStamp(0.0);
        track.addEvent(signature);
    }
    else
    {
        double lastBpm = -1.0;
        int lastNumerator = -1;
        int lastDenominator = -1;
        bool firstPoint = true;
        for (const auto& point : take.timeline)
        {
            const auto tick = firstPoint ? 0.0 : toTicks(point.ppq, take.originPpq);
            if (std::abs(point.bpm - lastBpm) > 0.0001)
            {
                auto tempo = juce::MidiMessage::tempoMetaEvent(tempoMicrosecondsPerQuarter(point.bpm));
                tempo.setTimeStamp(tick);
                track.addEvent(tempo);
                lastBpm = point.bpm;
            }
            if (point.numerator != lastNumerator || point.denominator != lastDenominator)
            {
                auto signature = juce::MidiMessage::timeSignatureMetaEvent(point.numerator, point.denominator);
                signature.setTimeStamp(tick);
                track.addEvent(signature);
                lastNumerator = point.numerator;
                lastDenominator = point.denominator;
            }
            firstPoint = false;
        }
    }

    auto orderedEvents = take.events;
    std::stable_sort(orderedEvents.begin(), orderedEvents.end(), [] (const auto& a, const auto& b)
    {
        return a.ppq < b.ppq;
    });

    std::array<std::array<int, 128>, 16> activeNotes {};
    for (const auto& event : orderedEvents)
    {
        auto message = event.message;
        message.setTimeStamp(toCompensatedEventTicks(take, event.ppq));
        track.addEvent(message);

        if (message.isNoteOn())
        {
            auto& count = activeNotes[static_cast<size_t>(message.getChannel() - 1)]
                                     [static_cast<size_t>(message.getNoteNumber())];
            ++count;
        }
        else if (message.isNoteOff())
        {
            auto& count = activeNotes[static_cast<size_t>(message.getChannel() - 1)]
                                     [static_cast<size_t>(message.getNoteNumber())];
            count = std::max(0, count - 1);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            activeNotes[static_cast<size_t>(message.getChannel() - 1)].fill(0);
        }
    }

    const auto stopTick = std::max(toTicks(take.endPpq, take.originPpq), 1.0);
    const auto compensatedStopTick = std::max(1.0,
                                               stopTick - compensationTicks(take, take.endPpq));
    for (size_t channel = 0; channel < activeNotes.size(); ++channel)
        for (size_t note = 0; note < activeNotes[channel].size(); ++note)
            for (int count = activeNotes[channel][note]; count > 0; --count)
            {
                auto noteOff = juce::MidiMessage::noteOff(static_cast<int>(channel + 1),
                                                          static_cast<int>(note));
                noteOff.setTimeStamp(compensatedStopTick);
                track.addEvent(noteOff);
            }

    auto end = juce::MidiMessage::endOfTrack();
    end.setTimeStamp(stopTick + 1.0);
    track.addEvent(end);
    track.sort();
    file.addTrack(track);
    return file;
}

bool MidiExport::writeFile(const MidiCaptureTake& take,
                           const juce::File& destination,
                           juce::String& error)
{
    if (! take.valid)
    {
        error = "No completed capture is ready.";
        return false;
    }

    if (! destination.getParentDirectory().createDirectory())
    {
        error = "Could not create the destination folder.";
        return false;
    }

    destination.deleteFile();
    juce::FileOutputStream output(destination);
    if (! output.openedOk())
    {
        error = output.getStatus().getErrorMessage();
        return false;
    }

    auto midi = createFile(take, destination.getFileNameWithoutExtension());
    if (! midi.writeTo(output))
    {
        error = "Could not write the MIDI file.";
        return false;
    }
    output.flush();
    return true;
}

juce::String MidiExport::suggestedFileName(const MidiCaptureTake& take)
{
    // Standard MIDI text metadata has no reliable Unicode encoding marker and
    // Logic may interpret UTF-8 bytes as legacy text. These ASCII kaomoji-style
    // parts retain thousands of combinations without mojibake.
    static constexpr std::array<const char*, 24> eyes
    {{
        "^", "-", "_", "o", "O", "0", "x", "X",
        "T", ";", "Q", "q", "9", "6", "@", "*",
        "+", "=", ".", "u", "n", ">", "<", "v"
    }};
    static constexpr std::array<const char*, 18> mouths
    {{
        "_", ".", "o", "O", "w", "W", "v", "V", "3",
        "-", "~", "^", "x", "m", "n", "u", "e", "c"
    }};

    auto& random = juce::Random::getSystemRandom();
    const auto leftEye = juce::String(eyes[static_cast<size_t>(random.nextInt(static_cast<int>(eyes.size())))]);
    const auto rightEye = random.nextBool()
                            ? leftEye
                            : juce::String(eyes[static_cast<size_t>(random.nextInt(static_cast<int>(eyes.size())))]);
    const auto mouth = juce::String(mouths[static_cast<size_t>(random.nextInt(static_cast<int>(mouths.size())))]);
    const auto core = leftEye + mouth + rightEye;

    juce::String face;
    switch (random.nextInt(12))
    {
        case 0:  face = "(" + core + ")"; break;
        case 1:  face = "[(" + core + ")]"; break;
        case 2:  face = "{(" + core + ")}"; break;
        case 3:  face = "<(" + core + ")>"; break;
        case 4:  face = "~(" + core + ")~"; break;
        case 5:  face = "*(" + core + ")*"; break;
        case 6:  face = "=(" + core + ")="; break;
        case 7:  face = ".(" + core + ")."; break;
        case 8:  face = "o(" + core + ")o"; break;
        case 9:  face = "^(" + core + ")^"; break;
        case 10: face = "+(" + core + ")+"; break;
        default: face = "@(" + core + ")@"; break;
    }

    juce::ignoreUnused(take);
    return face + ".mid";
}
