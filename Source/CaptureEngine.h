#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <vector>

enum class CaptureState : int
{
    idle,
    armed,
    recording,
    ready
};

struct CaptureTransport
{
    bool valid = false;
    bool playing = false;
    double ppq = 0.0;
    double bpm = 120.0;
    double barStartPpq = 0.0;
    int numerator = 4;
    int denominator = 4;
    juce::int64 barCount = -1;
};

struct CaptureTimelinePoint
{
    double ppq = 0.0;
    double bpm = 120.0;
    int numerator = 4;
    int denominator = 4;
};

struct CapturedMidiEvent
{
    double ppq = 0.0;
    juce::MidiMessage message;
};

struct MidiCaptureTake
{
    bool valid = false;
    bool overflowed = false;
    bool transportJumped = false;
    double startPpq = 0.0;
    double originPpq = 0.0;
    double endPpq = 0.0;
    double hostSampleRate = 44100.0;
    juce::int64 startBarNumber = 1;
    std::vector<CapturedMidiEvent> events;
    std::vector<CaptureTimelinePoint> timeline;
};

class CaptureEngine
{
public:
    static constexpr size_t maxEvents = 131072;
    static constexpr size_t maxMidiBytes = 4 * 1024 * 1024;
    static constexpr size_t maxTimelinePoints = 4096;

    bool arm();
    void requestStop();
    bool clear();

    void processBlock(const juce::MidiBuffer& midi,
                      const CaptureTransport& transport,
                      double sampleRate,
                      int numSamples) noexcept;

    [[nodiscard]] CaptureState getState() const noexcept { return state.load(std::memory_order_acquire); }
    [[nodiscard]] size_t getEventCount() const noexcept { return eventCount.load(std::memory_order_acquire); }
    [[nodiscard]] double getStartPpq() const noexcept { return startPpq.load(std::memory_order_acquire); }
    [[nodiscard]] double getOriginPpq() const noexcept { return originPpq.load(std::memory_order_acquire); }
    [[nodiscard]] double getEndPpq() const noexcept { return endPpq.load(std::memory_order_acquire); }
    [[nodiscard]] juce::int64 getStartBarNumber() const noexcept { return startBarNumber.load(std::memory_order_acquire); }
    [[nodiscard]] bool didOverflow() const noexcept { return overflowed.load(std::memory_order_acquire); }

    [[nodiscard]] MidiCaptureTake snapshot() const;

private:
    struct StoredEvent
    {
        double ppq = 0.0;
        juce::uint32 byteOffset = 0;
        juce::uint32 byteSize = 0;
    };

    void beginCapture(const CaptureTransport&, double sampleRate) noexcept;
    void finishCapture(double finishPpq, bool jumped = false) noexcept;
    bool appendTimelinePoint(const CaptureTransport&, double capturePpq) noexcept;
    bool appendEvent(double ppq, const juce::uint8* data, int numBytes) noexcept;
    static double beatsPerBar(const CaptureTransport&) noexcept;

    std::atomic<CaptureState> state { CaptureState::idle };
    std::atomic<bool> stopRequested { false };
    std::atomic<size_t> eventCount { 0 };
    std::atomic<size_t> byteCount { 0 };
    std::atomic<size_t> timelineCount { 0 };

    std::atomic<double> startPpq { 0.0 };
    std::atomic<double> originPpq { 0.0 };
    std::atomic<double> endPpq { 0.0 };
    std::atomic<double> captureSampleRate { 44100.0 };
    std::atomic<juce::int64> startBarNumber { 1 };
    std::atomic<bool> overflowed { false };
    std::atomic<bool> transportJumped { false };

    double lastBlockEndPpq = 0.0;
    double captureCursorPpq = 0.0;
    double expectedNextHostPpq = 0.0;
    double hostToCaptureOffsetPpq = 0.0;
    int capturedBlockCount = 0;
    bool captureConfirmed = false;
    double lastTimelineBpm = -1.0;
    int lastTimelineNumerator = -1;
    int lastTimelineDenominator = -1;

    std::array<StoredEvent, maxEvents> events {};
    std::array<juce::uint8, maxMidiBytes> midiBytes {};
    std::array<CaptureTimelinePoint, maxTimelinePoints> timeline {};
};
