#include "CaptureEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

bool CaptureEngine::arm()
{
    auto expected = state.load(std::memory_order_acquire);
    if (expected == CaptureState::recording || expected == CaptureState::armed)
        return false;

    eventCount.store(0, std::memory_order_relaxed);
    byteCount.store(0, std::memory_order_relaxed);
    timelineCount.store(0, std::memory_order_relaxed);
    overflowed.store(false, std::memory_order_relaxed);
    transportJumped.store(false, std::memory_order_relaxed);
    stopRequested.store(false, std::memory_order_relaxed);
    state.store(CaptureState::armed, std::memory_order_release);
    return true;
}

void CaptureEngine::requestStop()
{
    const auto current = state.load(std::memory_order_acquire);
    if (current == CaptureState::armed)
        state.store(CaptureState::idle, std::memory_order_release);
    else if (current == CaptureState::recording)
        stopRequested.store(true, std::memory_order_release);
}

bool CaptureEngine::clear()
{
    const auto current = state.load(std::memory_order_acquire);
    if (current == CaptureState::recording || current == CaptureState::armed)
        return false;

    eventCount.store(0, std::memory_order_relaxed);
    byteCount.store(0, std::memory_order_relaxed);
    timelineCount.store(0, std::memory_order_relaxed);
    overflowed.store(false, std::memory_order_relaxed);
    transportJumped.store(false, std::memory_order_relaxed);
    state.store(CaptureState::idle, std::memory_order_release);
    return true;
}

double CaptureEngine::beatsPerBar(const CaptureTransport& t) noexcept
{
    const auto denominator = t.denominator > 0 ? t.denominator : 4;
    return static_cast<double>(std::max(1, t.numerator)) * 4.0 / static_cast<double>(denominator);
}

void CaptureEngine::beginCapture(const CaptureTransport& t, double sampleRate) noexcept
{
    eventCount.store(0, std::memory_order_relaxed);
    byteCount.store(0, std::memory_order_relaxed);
    timelineCount.store(0, std::memory_order_relaxed);
    overflowed.store(false, std::memory_order_relaxed);
    transportJumped.store(false, std::memory_order_relaxed);

    const auto safeRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const auto barLength = beatsPerBar(t);
    const auto rawStart = std::isfinite(t.ppq) ? t.ppq : 0.0;
    const auto nearestBar = std::round(rawStart / barLength) * barLength;
    const auto stableStart = std::abs(rawStart - nearestBar) <= 1.0 / 32.0 ? nearestBar : rawStart;
    const auto barStart = std::floor((stableStart + 1.0e-9) / barLength) * barLength;
    const auto barNumber = static_cast<juce::int64>(std::floor((barStart + 1.0e-9) / barLength)) + 1;

    startPpq.store(stableStart, std::memory_order_relaxed);
    originPpq.store(barStart, std::memory_order_relaxed);
    endPpq.store(stableStart, std::memory_order_relaxed);
    captureSampleRate.store(safeRate, std::memory_order_relaxed);
    startBarNumber.store(std::max<juce::int64>(1, barNumber), std::memory_order_relaxed);
    captureCursorPpq = stableStart;
    lastBlockEndPpq = stableStart;
    expectedNextHostPpq = rawStart;
    hostToCaptureOffsetPpq = stableStart - rawStart;
    capturedBlockCount = 0;
    captureConfirmed = false;
    lastTimelineBpm = -1.0;
    lastTimelineNumerator = -1;
    lastTimelineDenominator = -1;
    appendTimelinePoint(t, stableStart);
    state.store(CaptureState::recording, std::memory_order_release);
}

void CaptureEngine::finishCapture(double finishPpq, bool jumped) noexcept
{
    const auto safeFinish = std::max({ finishPpq,
                                       startPpq.load(std::memory_order_relaxed),
                                       lastBlockEndPpq });
    endPpq.store(safeFinish, std::memory_order_relaxed);
    if (jumped)
        transportJumped.store(true, std::memory_order_relaxed);
    stopRequested.store(false, std::memory_order_relaxed);
    state.store(CaptureState::ready, std::memory_order_release);
}

bool CaptureEngine::appendTimelinePoint(const CaptureTransport& t, double capturePpq) noexcept
{
    const auto bpm = t.bpm > 0.0 && std::isfinite(t.bpm) ? t.bpm : 120.0;
    const auto numerator = std::max(1, t.numerator);
    const auto denominator = std::max(1, t.denominator);

    if (std::abs(bpm - lastTimelineBpm) < 0.0001
        && numerator == lastTimelineNumerator
        && denominator == lastTimelineDenominator)
        return true;

    const auto index = timelineCount.load(std::memory_order_relaxed);
    if (index >= maxTimelinePoints)
    {
        overflowed.store(true, std::memory_order_relaxed);
        return false;
    }

    timeline[index] = { capturePpq, bpm, numerator, denominator };
    lastTimelineBpm = bpm;
    lastTimelineNumerator = numerator;
    lastTimelineDenominator = denominator;
    timelineCount.store(index + 1, std::memory_order_release);
    return true;
}

bool CaptureEngine::appendEvent(double ppq, const juce::uint8* data, int numBytes) noexcept
{
    if (data == nullptr || numBytes <= 0)
        return true;
    const auto size = static_cast<size_t>(numBytes);

    const auto index = eventCount.load(std::memory_order_relaxed);
    const auto offset = byteCount.load(std::memory_order_relaxed);
    if (index >= maxEvents || offset + size > maxMidiBytes)
    {
        overflowed.store(true, std::memory_order_relaxed);
        return false;
    }

    std::memcpy(midiBytes.data() + offset, data, size);
    events[index] = { ppq, static_cast<juce::uint32>(offset), static_cast<juce::uint32>(size) };
    byteCount.store(offset + size, std::memory_order_relaxed);
    eventCount.store(index + 1, std::memory_order_release);
    return true;
}

void CaptureEngine::processBlock(const juce::MidiBuffer& midi,
                                 const CaptureTransport& t,
                                 double sampleRate,
                                 int numSamples) noexcept
{
    auto current = state.load(std::memory_order_acquire);
    if (current == CaptureState::armed)
    {
        if (! t.valid || ! t.playing)
            return;
        beginCapture(t, sampleRate);
        current = CaptureState::recording;
    }

    if (current != CaptureState::recording)
        return;

    if (stopRequested.exchange(false, std::memory_order_acq_rel))
    {
        if (captureConfirmed)
            finishCapture(lastBlockEndPpq);
        else
            state.store(CaptureState::idle, std::memory_order_release);
        return;
    }

    if (! t.valid)
        return;

    if (! t.playing)
    {
        if (captureConfirmed)
        {
            finishCapture(lastBlockEndPpq);
        }
        else
        {
            // Logic may briefly report playing and then stopped while it moves
            // to the requested start position. That is not a completed take.
            eventCount.store(0, std::memory_order_relaxed);
            byteCount.store(0, std::memory_order_relaxed);
            timelineCount.store(0, std::memory_order_relaxed);
            state.store(CaptureState::armed, std::memory_order_release);
        }
        return;
    }

    const auto safeRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const auto safeBpm = t.bpm > 0.0 && std::isfinite(t.bpm) ? t.bpm : 120.0;
    const auto ppqPerSample = safeBpm / (60.0 * safeRate);
    const auto expectedBlockLength = std::max(0, numSamples) * ppqPerSample;
    auto hostBlockStartPpq = t.ppq + hostToCaptureOffsetPpq;
    if (capturedBlockCount > 0)
    {
        const auto positionError = std::abs(t.ppq - expectedNextHostPpq);
        const auto positionTolerance = std::max(1.0 / 64.0, expectedBlockLength * 8.0);
        if (positionError > positionTolerance)
        {
            if (capturedBlockCount < 8)
            {
                // Logic can announce playback one callback before moving the
                // playhead to the requested start. Re-lock instead of ending
                // the take and discard only that provisional startup block.
                beginCapture(t, safeRate);
            }
            else
            {
                // Once started, keep the captured performance monotonic even
                // if the host cycles or seeks while playback remains active.
                transportJumped.store(true, std::memory_order_relaxed);
                hostToCaptureOffsetPpq += captureCursorPpq - hostBlockStartPpq;
            }
        }
    }

    hostBlockStartPpq = t.ppq + hostToCaptureOffsetPpq;
    auto captureBlockStartPpq = hostBlockStartPpq;
    if (capturedBlockCount > 0)
    {
        // Logic's PPQ report can wobble by a few samples between callbacks.
        // Treat that as reporting jitter, not musical timing: the audio
        // sample clock has the exact event location. Larger discrepancies are
        // retained as real host overlaps/gaps, tempo boundaries, or seeks.
        constexpr double hostPpqJitterAllowanceSamples = 8.0;
        const auto jitterAllowancePpq = hostPpqJitterAllowanceSamples * ppqPerSample;
        if (std::abs(hostBlockStartPpq - captureCursorPpq) <= jitterAllowancePpq)
            captureBlockStartPpq = captureCursorPpq;
    }
    appendTimelinePoint(t, captureBlockStartPpq);

    for (const auto metadata : midi)
    {
        const auto eventPpq = captureBlockStartPpq
                              + static_cast<double>(metadata.samplePosition) * ppqPerSample;
        if (! appendEvent(eventPpq, metadata.data, metadata.numBytes))
        {
            finishCapture(eventPpq);
            return;
        }
    }

    captureCursorPpq = captureBlockStartPpq + expectedBlockLength;
    lastBlockEndPpq = captureCursorPpq;
    expectedNextHostPpq = t.ppq + expectedBlockLength;
    ++capturedBlockCount;
    captureConfirmed = capturedBlockCount >= 2;
    endPpq.store(lastBlockEndPpq, std::memory_order_relaxed);
}

MidiCaptureTake CaptureEngine::snapshot() const
{
    MidiCaptureTake take;
    if (state.load(std::memory_order_acquire) != CaptureState::ready)
        return take;

    take.valid = true;
    take.overflowed = overflowed.load(std::memory_order_acquire);
    take.transportJumped = transportJumped.load(std::memory_order_acquire);
    take.startPpq = startPpq.load(std::memory_order_acquire);
    take.originPpq = originPpq.load(std::memory_order_acquire);
    take.endPpq = endPpq.load(std::memory_order_acquire);
    take.hostSampleRate = captureSampleRate.load(std::memory_order_acquire);
    take.startBarNumber = startBarNumber.load(std::memory_order_acquire);

    const auto pointCount = timelineCount.load(std::memory_order_acquire);
    take.timeline.assign(timeline.begin(), timeline.begin() + static_cast<std::ptrdiff_t>(pointCount));

    const auto count = eventCount.load(std::memory_order_acquire);
    take.events.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        const auto& item = events[i];
        take.events.push_back({ item.ppq,
                               juce::MidiMessage(midiBytes.data() + item.byteOffset,
                                                 static_cast<int>(item.byteSize),
                                                 item.ppq) });
    }
    return take;
}
