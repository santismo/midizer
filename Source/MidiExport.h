#pragma once

#include "CaptureEngine.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace MidiExport
{
// Keep the division below the 15-bit SMF PPQ limit while making one export
// tick shorter than 2.5 samples at 48 kHz / 38 BPM.  This avoids throwing
// away the sample-accurate correction when the SMF is written as integers.
constexpr int ticksPerQuarterNote = 30720;
// Fallback for hosts/sample rates without a calibrated Logic drag profile.
// Keeping this in samples is important: a fixed number of MIDI ticks
// represents a different duration whenever the project tempo changes.
constexpr double captureTimingCompensationSamples = 250.0;

juce::MidiFile createFile(const MidiCaptureTake& take,
                          juce::String trackName = "MidiCap Capture");
bool writeFile(const MidiCaptureTake& take, const juce::File& destination, juce::String& error);
juce::String suggestedFileName(const MidiCaptureTake& take);
}
