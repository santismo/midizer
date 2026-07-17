#pragma once

#include "CaptureEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

class MidiCapAudioProcessor final : public juce::AudioProcessor
{
public:
    MidiCapAudioProcessor();
    ~MidiCapAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override { return true; }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock(juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    bool armCapture() { return capture.arm(); }
    void stopCapture() { capture.requestStop(); }
    bool clearCapture() { return capture.clear(); }
    [[nodiscard]] CaptureState getCaptureState() const noexcept { return capture.getState(); }
    [[nodiscard]] size_t getCapturedEventCount() const noexcept { return capture.getEventCount(); }
    [[nodiscard]] juce::int64 getCaptureStartBar() const noexcept { return capture.getStartBarNumber(); }
    [[nodiscard]] double getCaptureStartPpq() const noexcept { return capture.getStartPpq(); }
    [[nodiscard]] double getCaptureEndPpq() const noexcept { return capture.getEndPpq(); }
    [[nodiscard]] double getHostSampleRate() const noexcept { return hostSampleRate.load(); }
    [[nodiscard]] bool captureOverflowed() const noexcept { return capture.didOverflow(); }

    juce::File createTemporaryMidiFile(juce::String& error) const;

private:
    CaptureTransport readTransport() const;

    template <typename SampleType>
    void process(juce::AudioBuffer<SampleType>&, juce::MidiBuffer&);

    CaptureEngine capture;
    std::atomic<double> hostSampleRate { 44100.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiCapAudioProcessor)
};
