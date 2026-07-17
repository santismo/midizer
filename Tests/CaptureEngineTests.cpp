#include "CaptureEngine.h"
#include "MidiExport.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>

namespace
{
int failures = 0;

void expect(bool condition, const char* message)
{
    if (! condition)
    {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

bool closeTo(double actual, double expected, double epsilon = 0.00001)
{
    return std::abs(actual - expected) <= epsilon;
}

CaptureTransport transport(double ppq, bool playing = true)
{
    CaptureTransport t;
    t.valid = true;
    t.playing = playing;
    t.ppq = ppq;
    t.bpm = 120.0;
    t.barStartPpq = std::floor(ppq / 4.0) * 4.0;
    t.numerator = 4;
    t.denominator = 4;
    t.barCount = static_cast<juce::int64>(std::floor(ppq / 4.0));
    return t;
}

void testTransportAwareCaptureAndExport()
{
    auto engine = std::make_unique<CaptureEngine>();
    expect(engine->arm(), "capture should arm from idle");

    juce::MidiBuffer empty;
    engine->processBlock(empty, transport(5.0, false), 48000.0, 512);
    expect(engine->getState() == CaptureState::armed, "armed capture must wait for transport playback");

    juce::MidiBuffer input;
    input.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 12000);
    input.addEvent(juce::MidiMessage::controllerEvent(1, 1, 64), 18000);
    const auto beforeCount = input.getNumEvents();
    auto start = transport(5.25);
    start.barStartPpq = 4.0;
    start.barCount = 1;
    engine->processBlock(input, start, 48000.0, 24000);

    expect(input.getNumEvents() == beforeCount, "capture must not alter the live MIDI buffer");
    expect(engine->getState() == CaptureState::recording, "first playing block should begin capture");
    expect(engine->getEventCount() == 2, "all MIDI events should be captured");

    engine->processBlock(empty, transport(6.25), 48000.0, 480);
    engine->processBlock(empty, transport(6.27, false), 48000.0, 512);
    expect(engine->getState() == CaptureState::ready, "transport stop should finalize the take");

    const auto take = engine->snapshot();
    expect(take.valid, "ready take should snapshot");
    expect(closeTo(take.originPpq, 4.0), "take origin should be containing bar start");
    expect(closeTo(take.startPpq, 5.25), "capture start PPQ should follow the host");
    expect(take.startBarNumber == 2, "host bar count should become one-based bar number");
    expect(take.events.size() == 2, "snapshot should retain each event");
    expect(closeTo(take.events.front().ppq, 5.75), "sample offset should convert to PPQ at host tempo");
    expect(closeTo(take.hostSampleRate, 48000.0), "host sample rate should be recorded as metadata");

    const auto file = MidiExport::createFile(take, "Midizer (^_^) - Bar 2");
    expect(file.getTimeFormat() == MidiExport::ticksPerQuarterNote, "SMF should use high-resolution PPQ");
    expect(file.getNumTracks() == 1, "SMF should contain one track");

    bool foundNote = false;
    bool foundNoteOff = false;
    bool foundTempo = false;
    bool foundSignature = false;
    bool foundRegionName = false;
    if (const auto* track = file.getTrack(0))
        for (int i = 0; i < track->getNumEvents(); ++i)
        {
            const auto message = track->getEventPointer(i)->message;
            if (message.isNoteOn())
            {
                foundNote = true;
                const auto expectedTick = 1.75 * MidiExport::ticksPerQuarterNote
                                          - MidiExport::captureTimingCompensationSamples * 120.0
                                            * MidiExport::ticksPerQuarterNote / (60.0 * 48000.0);
                expect(closeTo(message.getTimeStamp(), expectedTick),
                       "bar-aligned note should include the sample-time Logic compensation");
            }
            if (message.isNoteOff())
            {
                foundNoteOff = true;
                expect(message.getTimeStamp() >= 2160.0, "dangling note should close at transport stop");
            }
            foundTempo = foundTempo || message.isTempoMetaEvent();
            foundSignature = foundSignature || message.isTimeSignatureMetaEvent();
            foundRegionName = foundRegionName
                              || (message.isTrackNameEvent()
                                  && message.getTextFromTextMetaEvent() == "Midizer (^_^) - Bar 2");
            if (message.isTempoMetaEvent() || message.isTimeSignatureMetaEvent())
                expect(closeTo(message.getTimeStamp(), 0.0), "initial tempo map should begin at exported bar origin");
        }
    expect(foundNote, "export should include captured note-on");
    expect(foundNoteOff, "export should synthesize a missing note-off");
    expect(foundTempo, "export should include tempo metadata");
    expect(foundSignature, "export should include time-signature metadata");
    expect(foundRegionName, "export should embed the filename-safe emoticon as the Logic region name");
}

void testEmptyTakeKeepsTransportDuration()
{
    auto engine = std::make_unique<CaptureEngine>();
    engine->arm();
    juce::MidiBuffer empty;
    engine->processBlock(empty, transport(8.0), 44100.0, 22050);
    engine->processBlock(empty, transport(9.0), 44100.0, 512);
    engine->processBlock(empty, transport(9.0232199546, false), 44100.0, 256);
    const auto take = engine->snapshot();
    expect(take.valid && take.events.empty(), "an empty transport pass should still create a take");
    const auto midi = MidiExport::createFile(take);
    const auto* track = midi.getTrack(0);
    expect(track != nullptr && track->getEndTime() >= MidiExport::ticksPerQuarterNote,
           "empty take should preserve elapsed silence");
}

void testExportCompensatesMeasuredLogicOffset()
{
    MidiCaptureTake take;
    take.valid = true;
    take.originPpq = 0.0;
    take.startPpq = 0.0;
    take.endPpq = 1.0;
    take.hostSampleRate = 48000.0;
    const auto compensationTicks = MidiExport::captureTimingCompensationSamples * 120.0
                                   * MidiExport::ticksPerQuarterNote / (60.0 * take.hostSampleRate);
    take.events.push_back({ compensationTicks / MidiExport::ticksPerQuarterNote,
                            juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(100)) });
    take.events.push_back({ (compensationTicks + 15.0) / MidiExport::ticksPerQuarterNote,
                            juce::MidiMessage::noteOff(1, 36) });

    const auto midi = MidiExport::createFile(take);
    const auto* track = midi.getTrack(0);
    expect(track != nullptr, "compensation test should create a MIDI track");
    if (track == nullptr)
        return;

    double noteOnTick = -1.0;
    double noteOffTick = -1.0;
    for (int i = 0; i < track->getNumEvents(); ++i)
    {
        const auto message = track->getEventPointer(i)->message;
        if (message.isNoteOn())
            noteOnTick = message.getTimeStamp();
        else if (message.isNoteOff())
            noteOffTick = message.getTimeStamp();
    }

    expect(closeTo(noteOnTick, 0.0),
           "the measured 10-tick late note should export exactly on the grid");
    expect(closeTo(noteOffTick, 15.0),
           "note duration should remain unchanged by export compensation");
    expect(closeTo(track->getEndTime(), MidiExport::ticksPerQuarterNote + 1.0),
           "timing compensation must not move the bar-aligned region end");
}

double exportedNoteOnTick(const MidiCaptureTake& take)
{
    const auto midi = MidiExport::createFile(take);
    const auto* track = midi.getTrack(0);
    if (track == nullptr)
        return -1.0;

    for (int i = 0; i < track->getNumEvents(); ++i)
        if (const auto message = track->getEventPointer(i)->message; message.isNoteOn())
            return message.getTimeStamp();

    return -1.0;
}

void testExportCompensationUsesSamplesAtEveryTempo()
{
    MidiCaptureTake take;
    take.valid = true;
    take.originPpq = 0.0;
    take.startPpq = 0.0;
    take.endPpq = 3.0;
    take.hostSampleRate = 48000.0;
    take.timeline = {
        { 0.0, 120.0, 4, 4 },
        { 1.0, 156.0, 4, 4 }
    };

    const auto earlyEventTick = 0.5 * MidiExport::ticksPerQuarterNote;
    const auto lateEventTick = 2.0 * MidiExport::ticksPerQuarterNote;
    take.events.push_back({ earlyEventTick / MidiExport::ticksPerQuarterNote,
                            juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(100)) });
    take.events.push_back({ 2.0, juce::MidiMessage::noteOff(1, 48) });
    const auto earlyExportedTick = exportedNoteOnTick(take);

    take.events.clear();
    take.events.push_back({ lateEventTick / MidiExport::ticksPerQuarterNote,
                            juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)) });
    take.events.push_back({ 2.5, juce::MidiMessage::noteOff(1, 60) });
    const auto lateExportedTick = exportedNoteOnTick(take);

    const auto earlyCorrection = earlyEventTick - earlyExportedTick;
    const auto lateCorrection = lateEventTick - lateExportedTick;
    expect(closeTo(earlyCorrection, 320.0),
           "120 BPM should convert 250 samples to 320 ticks at high PPQ");
    expect(closeTo(lateCorrection, 416.0),
           "156 BPM should convert the same 250 samples to 416 ticks at high PPQ");

    const auto correctionSamples = [] (double ticks, double bpm)
    {
        return ticks / MidiExport::ticksPerQuarterNote * 60.0 / bpm * 48000.0;
    };
    expect(closeTo(correctionSamples(earlyCorrection, 120.0),
                   MidiExport::captureTimingCompensationSamples),
           "120 BPM correction must remain exactly 250 samples");
    expect(closeTo(correctionSamples(lateCorrection, 156.0),
                   MidiExport::captureTimingCompensationSamples),
           "high-tempo correction must remain exactly 250 samples");
}

double serializedNoteOnTick(const MidiCaptureTake& take)
{
    const auto source = MidiExport::createFile(take);
    juce::MemoryOutputStream bytes;
    if (! source.writeTo(bytes))
        return -1.0;

    juce::MemoryInputStream input(bytes.getData(), bytes.getDataSize(), false);
    juce::MidiFile decoded;
    if (! decoded.readFrom(input, false))
        return -1.0;

    const auto* track = decoded.getTrack(0);
    if (track == nullptr)
        return -1.0;

    for (int i = 0; i < track->getNumEvents(); ++i)
        if (const auto message = track->getEventPointer(i)->message; message.isNoteOn())
            return message.getTimeStamp();

    return -1.0;
}

void testSerializedTimingResolutionAtMeasuredTempos()
{
    for (const auto bpm : { 38.0, 88.0, 141.0 })
    {
        MidiCaptureTake take;
        take.valid = true;
        take.originPpq = 0.0;
        take.startPpq = 0.0;
        take.endPpq = 8.0;
        take.hostSampleRate = 48000.0;
        take.timeline = { { 0.0, bpm, 4, 4 } };
        take.events.push_back({ 6.0,
                                juce::MidiMessage::noteOn(1, 72, static_cast<juce::uint8>(100)) });
        take.events.push_back({ 7.0, juce::MidiMessage::noteOff(1, 72) });

        const auto serializedTick = serializedNoteOnTick(take);
        const auto originalTick = 6.0 * MidiExport::ticksPerQuarterNote;
        const auto correctionSamples = (originalTick - serializedTick)
                                       / MidiExport::ticksPerQuarterNote * 60.0 / bpm * 48000.0;
        expect(serializedTick >= 0.0, "serialized MIDI should retain its note-on event");
        expect(std::abs(correctionSamples - MidiExport::captureTimingCompensationSamples) <= 1.25,
               "serialized high-resolution MIDI must retain the compensation within 1.25 samples");
    }
}

void testLogic44100DragPlacementCalibration()
{
    struct Case
    {
        double bpm;
        double expectedSamples;
    };

    for (const auto& test : { Case { 38.0, 329.318363573405 },
                              Case { 88.0, 330.284019903792 },
                              Case { 141.0, 331.307615614002 },
                              Case { 165.0, 331.771130652587 } })
    {
        MidiCaptureTake take;
        take.valid = true;
        take.originPpq = 0.0;
        take.startPpq = 0.0;
        take.endPpq = 8.0;
        take.hostSampleRate = 44100.0;
        take.timeline = { { 0.0, test.bpm, 4, 4 } };
        take.events.push_back({ 6.0,
                                juce::MidiMessage::noteOn(1, 84, static_cast<juce::uint8>(100)) });
        take.events.push_back({ 7.0, juce::MidiMessage::noteOff(1, 84) });

        const auto exportedTick = exportedNoteOnTick(take);
        const auto originalTick = 6.0 * MidiExport::ticksPerQuarterNote;
        const auto correctionSamples = (originalTick - exportedTick)
                                       / MidiExport::ticksPerQuarterNote * 60.0 / test.bpm
                                       * take.hostSampleRate;
        expect(closeTo(correctionSamples, test.expectedSamples),
               "44.1 kHz Logic drag compensation should follow the measured tempo profile");
    }
}

void testStartupRelockCapturesDownstreamSequence()
{
    auto engine = std::make_unique<CaptureEngine>();
    engine->arm();
    juce::MidiBuffer staleInput;
    staleInput.addEvent(juce::MidiMessage::noteOn(1, 48, static_cast<juce::uint8>(100)), 0);
    engine->processBlock(staleInput, transport(12.0), 44100.0, 512);

    juce::MidiBuffer sequencerOutput;
    sequencerOutput.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
    sequencerOutput.addEvent(juce::MidiMessage::noteOn(1, 64, static_cast<juce::uint8>(100)), 0);
    sequencerOutput.addEvent(juce::MidiMessage::noteOn(1, 67, static_cast<juce::uint8>(100)), 0);
    engine->processBlock(sequencerOutput, transport(4.0), 44100.0, 512);

    juce::MidiBuffer noteOffs;
    noteOffs.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
    noteOffs.addEvent(juce::MidiMessage::noteOff(1, 64), 0);
    noteOffs.addEvent(juce::MidiMessage::noteOff(1, 67), 0);
    engine->processBlock(noteOffs, transport(4.0232199546), 44100.0, 512);
    expect(engine->getState() == CaptureState::recording,
           "Logic startup position correction must keep the take recording");
    expect(engine->getEventCount() == 6,
           "startup re-lock should discard stale input and retain downstream sequencer output");

    juce::MidiBuffer empty;
    engine->processBlock(empty, transport(4.0464399092, false), 44100.0, 512);
    const auto take = engine->snapshot();
    expect(engine->getState() == CaptureState::ready, "confirmed playback stop should finalize the take");
    expect(closeTo(take.startPpq, 4.0), "re-locked take should use the real Logic start position");
    expect(closeTo(take.originPpq, 4.0), "re-locked take should use the correct bar origin");
    expect(take.events.size() == 6, "completed take should contain sequencer notes and note-offs");
    for (const auto& event : take.events)
        expect(! (event.message.isNoteOn() && event.message.getNoteNumber() == 48),
               "stale pre-roll input must not leak into the take");
}

void testStartupTransportWobbleReturnsToArmed()
{
    auto engine = std::make_unique<CaptureEngine>();
    engine->arm();
    juce::MidiBuffer empty;
    engine->processBlock(empty, transport(20.0), 44100.0, 512);
    engine->processBlock(empty, transport(20.0232199546, false), 44100.0, 512);
    expect(engine->getState() == CaptureState::armed,
           "a one-block Logic startup wobble must not create a ready take");

    engine->processBlock(empty, transport(4.0), 44100.0, 512);
    engine->processBlock(empty, transport(4.0232199546), 44100.0, 512);
    expect(engine->getState() == CaptureState::recording,
           "stable playback should remain recording until transport stops");
    engine->processBlock(empty, transport(4.0464399092, false), 44100.0, 512);
    expect(engine->getState() == CaptureState::ready,
           "only a stop after stable playback should make the take ready");
}

void testHostBlockOverlapDoesNotAccumulateLatency()
{
    auto engine = std::make_unique<CaptureEngine>();
    engine->arm();
    constexpr double blockLengthPpq = 0.02;
    constexpr double hostAdvancePpq = 0.019;

    for (int block = 0; block < 10; ++block)
    {
        juce::MidiBuffer midi;
        if (block == 9)
            midi.addEvent(juce::MidiMessage::noteOn(1, 72, static_cast<juce::uint8>(100)), 0);
        engine->processBlock(midi, transport(block * hostAdvancePpq), 48000.0, 480);
    }

    juce::MidiBuffer empty;
    engine->processBlock(empty, transport(10.0 * hostAdvancePpq, false), 48000.0, 480);
    const auto take = engine->snapshot();
    expect(take.events.size() == 1, "overlap test should capture its downstream event");
    if (! take.events.empty())
        expect(closeTo(take.events.front().ppq, 9.0 * hostAdvancePpq),
               "small Logic block overlaps must not accumulate as exported MIDI latency");
    juce::ignoreUnused(blockLengthPpq);
}

void testSmallHostPpqJitterDoesNotMoveMidiEvents()
{
    auto engine = std::make_unique<CaptureEngine>();
    engine->arm();

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 480;
    constexpr double bpm = 165.0;
    const auto ppqPerSample = bpm / (60.0 * sampleRate);
    const auto blockLengthPpq = blockSize * ppqPerSample;

    juce::MidiBuffer empty;
    auto first = transport(0.0);
    first.bpm = bpm;
    engine->processBlock(empty, first, sampleRate, blockSize);

    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 75, static_cast<juce::uint8>(100)), 0);
    auto jittered = transport(blockLengthPpq + 4.0 * ppqPerSample);
    jittered.bpm = bpm;
    engine->processBlock(midi, jittered, sampleRate, blockSize);

    auto stopped = transport(2.0 * blockLengthPpq, false);
    stopped.bpm = bpm;
    engine->processBlock(empty, stopped, sampleRate, blockSize);
    const auto take = engine->snapshot();

    expect(take.events.size() == 1, "jitter test should retain its MIDI event");
    if (! take.events.empty())
        expect(closeTo(take.events.front().ppq, blockLengthPpq),
               "a four-sample PPQ wobble must not become a four-sample MIDI offset");
}

void testManualStopAndClear()
{
    auto engine = std::make_unique<CaptureEngine>();
    engine->arm();
    engine->requestStop();
    expect(engine->getState() == CaptureState::idle, "stopping while armed should disarm");
    expect(engine->clear(), "idle take should clear");

    juce::MidiBuffer empty;
    engine->arm();
    engine->processBlock(empty, transport(0.0), 44100.0, 512);
    engine->processBlock(empty, transport(0.0232199546), 44100.0, 512);
    expect(! engine->clear(), "active capture should not clear on the UI thread");
    engine->requestStop();
    engine->processBlock(empty, transport(0.0464399092), 44100.0, 512);
    expect(engine->getState() == CaptureState::ready, "manual recording stop should finalize on audio thread");
    expect(engine->clear() && engine->getState() == CaptureState::idle, "completed take should clear");
}

void testKaomojiExportNamesAreSafe()
{
    MidiCaptureTake take;
    take.valid = true;
    take.startBarNumber = 7;
    for (int i = 0; i < 100; ++i)
    {
        const auto name = MidiExport::suggestedFileName(take);
        expect(name.endsWithIgnoreCase(".mid"), "kaomoji export should retain its MIDI extension");
        expect(! name.containsAnyOf("/:\\"), "kaomoji export should remain safe as a macOS filename");
        expect(! name.containsIgnoreCase("LOL") && ! name.containsIgnoreCase("FART"),
               "kaomoji export should not fall back to English reaction words");
        expect(! name.containsIgnoreCase("Midizer") && ! name.containsIgnoreCase("Bar"),
               "imported Logic region name should contain only its face");
        for (const auto character : name)
            expect(static_cast<juce::uint32>(character) < 128,
                   "MIDI track-name kaomoji should be ASCII to prevent Logic mojibake");
    }
}
}

int main()
{
    testTransportAwareCaptureAndExport();
    testExportCompensatesMeasuredLogicOffset();
    testExportCompensationUsesSamplesAtEveryTempo();
    testSerializedTimingResolutionAtMeasuredTempos();
    testLogic44100DragPlacementCalibration();
    testEmptyTakeKeepsTransportDuration();
    testStartupRelockCapturesDownstreamSequence();
    testStartupTransportWobbleReturnsToArmed();
    testHostBlockOverlapDoesNotAccumulateLatency();
    testSmallHostPpqJitterDoesNotMoveMidiEvents();
    testManualStopAndClear();
    testKaomojiExportNamesAreSafe();

    if (failures == 0)
    {
        std::cout << "Midizer timing/export tests passed\n";
        return EXIT_SUCCESS;
    }

    std::cerr << failures << " Midizer test(s) failed\n";
    return EXIT_FAILURE;
}
