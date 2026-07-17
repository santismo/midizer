#pragma once

#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h>

class MidizerLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&,
                        bool highlighted, bool down) override;
};

class MidizerDragButton final : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<void()> onDragStart;

    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    bool dragStarted = false;
};

class MidizerAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit MidizerAudioProcessorEditor(MidizerAudioProcessor&);
    ~MidizerAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshControls();
    void beginMidiDrag();

    MidizerAudioProcessor& processorRef;
    MidizerLookAndFeel lookAndFeel;
    juce::Label titleLabel;
    juce::Label stateLabel;
    juce::Label detailLabel;
    juce::Label formatLabel;
    juce::TextButton armButton { "ARM" };
    juce::TextButton clearButton { "CLEAR" };
    MidizerDragButton dragButton { "DRAG MIDI" };
    juce::File lastExportedFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidizerAudioProcessorEditor)
};
