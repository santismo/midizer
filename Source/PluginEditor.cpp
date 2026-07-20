#include "PluginEditor.h"

namespace
{
const auto background = SongizerLogicLookAndFeel::window();
const auto panel = SongizerLogicLookAndFeel::panel();
const auto panelRaised = SongizerLogicLookAndFeel::raised();
const auto border = SongizerLogicLookAndFeel::line();
const auto white = SongizerLogicLookAndFeel::text();
const auto muted = SongizerLogicLookAndFeel::muted();
const auto green = SongizerLogicLookAndFeel::green();
const auto red = SongizerLogicLookAndFeel::red();
const auto amber = SongizerLogicLookAndFeel::orange();

void styleLabel(juce::Label& label, float size, juce::Colour colour, int style)
{
    label.setFont(juce::FontOptions(size, style == juce::Font::bold ? juce::Font::plain : style));
    label.setColour(juce::Label::textColourId, colour);
    label.setJustificationType(juce::Justification::centredLeft);
}
}

void MidizerDragButton::mouseDown(const juce::MouseEvent& event)
{
    dragStarted = false;
    juce::TextButton::mouseDown(event);
}

void MidizerDragButton::mouseDrag(const juce::MouseEvent& event)
{
    if (! dragStarted && event.getDistanceFromDragStart() > 4)
    {
        dragStarted = true;
        if (onDragStart)
            onDragStart();
        return;
    }
    juce::TextButton::mouseDrag(event);
}

void MidizerDragButton::mouseUp(const juce::MouseEvent& event)
{
    const auto wasDragging = dragStarted;
    dragStarted = false;
    if (! wasDragging)
        juce::TextButton::mouseUp(event);
    else
        repaint();
}

MidizerAudioProcessorEditor::MidizerAudioProcessorEditor(MidizerAudioProcessor& owner)
    : juce::AudioProcessorEditor(&owner), processorRef(owner)
{
    setResizable(false, false);
    setSize(440, 180);

    setLookAndFeel(&lookAndFeel);

    addAndMakeVisible(titleLabel);
    titleLabel.setText("Midizer", juce::dontSendNotification);
    styleLabel(titleLabel, 13.0f, white, juce::Font::plain);

    addAndMakeVisible(stateLabel);
    styleLabel(stateLabel, 14.0f, green, juce::Font::plain);
    stateLabel.setJustificationType(juce::Justification::centredLeft);

    addAndMakeVisible(detailLabel);
    styleLabel(detailLabel, 12.0f, muted, juce::Font::plain);

    addAndMakeVisible(formatLabel);
    styleLabel(formatLabel, 11.0f, muted, juce::Font::plain);
    formatLabel.setJustificationType(juce::Justification::centredRight);

    addAndMakeVisible(armButton);
    addAndMakeVisible(clearButton);
    addAndMakeVisible(dragButton);
    armButton.setColour(juce::TextButton::buttonColourId, panelRaised);
    clearButton.setColour(juce::TextButton::buttonColourId, panelRaised);
    dragButton.setColour(juce::TextButton::buttonColourId, panelRaised);
    armButton.setTooltip("Arm Midizer. Capture starts at the next Logic transport start and stops when playback stops.");
    clearButton.setTooltip("Clear the completed take.");
    dragButton.setTooltip("Drag the captured Standard MIDI File into Logic. Leading silence starts at the capture's containing bar.");

    armButton.onClick = [this]
    {
        const auto state = processorRef.getCaptureState();
        if (state == CaptureState::armed || state == CaptureState::recording)
            processorRef.stopCapture();
        else
            processorRef.armCapture();
        refreshControls();
    };
    clearButton.onClick = [this]
    {
        processorRef.clearCapture();
        lastExportedFile = juce::File();
        refreshControls();
    };
    dragButton.onClick = [this] { beginMidiDrag(); };
    dragButton.onDragStart = [this] { beginMidiDrag(); };

    refreshControls();
    startTimerHz(15);
}

MidizerAudioProcessorEditor::~MidizerAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void MidizerAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);
    const auto shell = getLocalBounds().reduced(8);
    g.setColour(panel);
    g.fillRoundedRectangle(shell.toFloat(), 5.0f);
    g.setColour(border);
    g.drawRoundedRectangle(shell.toFloat(), 5.0f, 1.0f);

    const auto display = juce::Rectangle<int>(14, 38, getWidth() - 28, 59);
    g.setColour(panelRaised);
    g.fillRoundedRectangle(display.toFloat(), 4.0f);
    g.setColour(border.withAlpha(0.72f));
    g.drawRoundedRectangle(display.toFloat(), 4.0f, 1.0f);

    const auto state = processorRef.getCaptureState();
    if (state == CaptureState::recording)
    {
        g.setColour(red);
        g.fillEllipse(23.0f, 47.0f, 7.0f, 7.0f);
    }
    else if (state == CaptureState::armed)
    {
        g.setColour(amber);
        g.fillEllipse(23.0f, 47.0f, 7.0f, 7.0f);
    }
}

void MidizerAudioProcessorEditor::resized()
{
    titleLabel.setBounds(20, 9, 190, 21);
    stateLabel.setBounds(36, 43, 365, 20);
    detailLabel.setBounds(24, 65, 275, 22);
    formatLabel.setBounds(287, 65, 125, 22);

    armButton.setBounds(18, 111, 112, 45);
    clearButton.setBounds(140, 111, 112, 45);
    dragButton.setBounds(262, 111, 160, 45);
}

void MidizerAudioProcessorEditor::timerCallback()
{
    refreshControls();
}

void MidizerAudioProcessorEditor::refreshControls()
{
    const auto state = processorRef.getCaptureState();
    const auto eventCount = processorRef.getCapturedEventCount();
    juce::String stateText;
    juce::Colour stateColour = muted;

    switch (state)
    {
        case CaptureState::idle:      stateText = "IDLE"; stateColour = muted; break;
        case CaptureState::armed:     stateText = "ARMED - PRESS PLAY"; stateColour = amber; break;
        case CaptureState::recording: stateText = "RECORDING"; stateColour = red; break;
        case CaptureState::ready:     stateText = "READY TO DRAG"; stateColour = green; break;
    }

    stateLabel.setText(stateText, juce::dontSendNotification);
    stateLabel.setColour(juce::Label::textColourId, stateColour);
    armButton.setButtonText(state == CaptureState::armed || state == CaptureState::recording ? "STOP" : "ARM");
    armButton.setToggleState(state == CaptureState::armed || state == CaptureState::recording,
                             juce::dontSendNotification);
    armButton.setColour(juce::TextButton::buttonColourId,
                        state == CaptureState::recording ? red : (state == CaptureState::armed ? amber : panelRaised));
    clearButton.setColour(juce::TextButton::buttonColourId,
                          state == CaptureState::ready ? amber.darker(0.38f) : panelRaised);
    dragButton.setColour(juce::TextButton::buttonColourId,
                         state == CaptureState::ready ? green.darker(0.38f) : panelRaised);
    clearButton.setEnabled(state == CaptureState::idle || state == CaptureState::ready);
    dragButton.setEnabled(state == CaptureState::ready);

    if (state == CaptureState::ready)
    {
        const auto duration = juce::jmax(0.0, processorRef.getCaptureEndPpq() - processorRef.getCaptureStartPpq());
        detailLabel.setText("Bar " + juce::String(processorRef.getCaptureStartBar())
                            + "  |  " + juce::String(eventCount) + " events  |  "
                            + juce::String(duration, 2) + " beats"
                            + (processorRef.captureOverflowed() ? "  |  CAPTURE FULL" : ""),
                            juce::dontSendNotification);
    }
    else if (state == CaptureState::recording)
    {
        detailLabel.setText(juce::String(eventCount) + " events captured", juce::dontSendNotification);
    }
    else if (state == CaptureState::armed)
    {
        detailLabel.setText("Press Play in Logic to begin", juce::dontSendNotification);
    }
    else
    {
        detailLabel.setText("Place last in the MIDI FX chain", juce::dontSendNotification);
    }

    formatLabel.setText(juce::String(processorRef.getHostSampleRate() / 1000.0, 1) + " kHz | 30,720 PPQ",
                        juce::dontSendNotification);
    repaint();
}

void MidizerAudioProcessorEditor::beginMidiDrag()
{
    if (processorRef.getCaptureState() != CaptureState::ready)
        return;

    juce::String error;
    const auto file = processorRef.createTemporaryMidiFile(error);
    if (! file.existsAsFile())
    {
        detailLabel.setText(error.isNotEmpty() ? error : "Could not create MIDI file",
                            juce::dontSendNotification);
        return;
    }

    lastExportedFile = file;
    juce::StringArray files;
    files.add(file.getFullPathName());
    juce::DragAndDropContainer::performExternalDragDropOfFiles(files, false, this);
}
