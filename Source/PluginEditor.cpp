#include "PluginEditor.h"

namespace
{
const auto background = juce::Colour(0xff08090b);
const auto panel = juce::Colour(0xff34363b);
const auto border = juce::Colour(0xff090a0c);
const auto white = juce::Colour(0xffd9dce2);
const auto muted = juce::Colour(0xff789878);
const auto green = juce::Colour(0xff55ee66);
const auto red = juce::Colour(0xffff4f55);
const auto amber = juce::Colour(0xffffc247);

void styleLabel(juce::Label& label, float size, juce::Colour colour, int style)
{
    label.setFont(juce::FontOptions("Menlo", size, style));
    label.setColour(juce::Label::textColourId, colour);
    label.setJustificationType(juce::Justification::centredLeft);
}
}

void MidiCapLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                              juce::Button& button,
                                              const juce::Colour&,
                                              bool highlighted,
                                              bool down)
{
    auto bounds = button.getLocalBounds().reduced(1);
    auto face = button.getToggleState() ? juce::Colour(0xff6c252b) : juce::Colour(0xff4a4d53);
    if (highlighted)
        face = face.brighter(0.08f);
    if (down)
        face = face.darker(0.22f);

    g.setColour(juce::Colour(0xff08090a));
    g.fillRect(bounds.expanded(1));
    g.setColour(face);
    g.fillRect(bounds);

    const auto topLeft = down ? juce::Colour(0xff17191d) : juce::Colour(0xff858991);
    const auto bottomRight = down ? juce::Colour(0xff858991) : juce::Colour(0xff17191d);
    g.setColour(topLeft);
    g.drawHorizontalLine(bounds.getY(), static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
    g.drawVerticalLine(bounds.getX(), static_cast<float>(bounds.getY()), static_cast<float>(bounds.getBottom()));
    g.setColour(bottomRight);
    g.drawHorizontalLine(bounds.getBottom(), static_cast<float>(bounds.getX()), static_cast<float>(bounds.getRight()));
    g.drawVerticalLine(bounds.getRight(), static_cast<float>(bounds.getY()), static_cast<float>(bounds.getBottom()));

    if (! button.isEnabled())
    {
        g.setColour(juce::Colour(0x9908090b));
        g.fillRect(bounds);
    }
}

void MidiCapLookAndFeel::drawButtonText(juce::Graphics& g,
                                        juce::TextButton& button,
                                        bool,
                                        bool down)
{
    g.setFont(juce::FontOptions("Menlo", 11.0f, juce::Font::bold));
    g.setColour(button.isEnabled() ? juce::Colour(0xffe0e3e8) : juce::Colour(0xff676a70));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().translated(0, down ? 1 : 0),
                     juce::Justification::centred, 1);
}

void MidiCapDragButton::mouseDown(const juce::MouseEvent& event)
{
    dragStarted = false;
    juce::TextButton::mouseDown(event);
}

void MidiCapDragButton::mouseDrag(const juce::MouseEvent& event)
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

void MidiCapDragButton::mouseUp(const juce::MouseEvent& event)
{
    const auto wasDragging = dragStarted;
    dragStarted = false;
    if (! wasDragging)
        juce::TextButton::mouseUp(event);
    else
        repaint();
}

MidiCapAudioProcessorEditor::MidiCapAudioProcessorEditor(MidiCapAudioProcessor& owner)
    : juce::AudioProcessorEditor(&owner), processorRef(owner)
{
    setResizable(false, false);
    setSize(440, 180);

    setLookAndFeel(&lookAndFeel);

    addAndMakeVisible(titleLabel);
    titleLabel.setText("MIDICAP 1.0.4", juce::dontSendNotification);
    styleLabel(titleLabel, 11.0f, white, juce::Font::bold);

    addAndMakeVisible(stateLabel);
    styleLabel(stateLabel, 14.0f, green, juce::Font::bold);
    stateLabel.setJustificationType(juce::Justification::centredLeft);

    addAndMakeVisible(detailLabel);
    styleLabel(detailLabel, 12.0f, muted, juce::Font::plain);

    addAndMakeVisible(formatLabel);
    styleLabel(formatLabel, 11.0f, muted, juce::Font::plain);
    formatLabel.setJustificationType(juce::Justification::centredRight);

    addAndMakeVisible(armButton);
    addAndMakeVisible(clearButton);
    addAndMakeVisible(dragButton);
    armButton.setTooltip("Arm MidiCap. Capture starts at the next Logic transport start and stops when playback stops.");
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

MidiCapAudioProcessorEditor::~MidiCapAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void MidiCapAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);
    const auto shell = getLocalBounds().reduced(5);
    g.setColour(panel);
    g.fillRect(shell);
    g.setColour(juce::Colour(0xff858991));
    g.drawHorizontalLine(shell.getY(), static_cast<float>(shell.getX()), static_cast<float>(shell.getRight()));
    g.drawVerticalLine(shell.getX(), static_cast<float>(shell.getY()), static_cast<float>(shell.getBottom()));
    g.setColour(juce::Colour(0xff111216));
    g.drawHorizontalLine(shell.getBottom(), static_cast<float>(shell.getX()), static_cast<float>(shell.getRight()));
    g.drawVerticalLine(shell.getRight(), static_cast<float>(shell.getY()), static_cast<float>(shell.getBottom()));

    const auto titleBar = juce::Rectangle<int>(9, 9, getWidth() - 18, 21);
    juce::ColourGradient titleGradient(juce::Colour(0xff315a9e), static_cast<float>(titleBar.getX()), 0.0f,
                                       juce::Colour(0xff14284f), static_cast<float>(titleBar.getRight()), 0.0f, false);
    g.setGradientFill(titleGradient);
    g.fillRect(titleBar);
    g.setColour(juce::Colour(0xff7191c3));
    g.drawRect(titleBar);

    const auto display = juce::Rectangle<int>(14, 38, getWidth() - 28, 59);
    g.setColour(juce::Colour(0xff090b09));
    g.fillRect(display.expanded(2));
    g.setColour(juce::Colour(0xff061407));
    g.fillRect(display);
    g.setColour(juce::Colour(0xff4c514d));
    g.drawHorizontalLine(display.getBottom(), static_cast<float>(display.getX()), static_cast<float>(display.getRight()));
    g.drawVerticalLine(display.getRight(), static_cast<float>(display.getY()), static_cast<float>(display.getBottom()));
    g.setColour(juce::Colour(0x1655ee66));
    for (int y = display.getY() + 3; y < display.getBottom(); y += 4)
        g.drawHorizontalLine(y, static_cast<float>(display.getX() + 2), static_cast<float>(display.getRight() - 2));

    g.setColour(juce::Colour(0xff15171b));
    g.fillEllipse(10.0f, 10.0f, 5.0f, 5.0f);
    g.fillEllipse(static_cast<float>(getWidth() - 15), 10.0f, 5.0f, 5.0f);
    g.setColour(juce::Colour(0xff858991));
    g.drawEllipse(10.0f, 10.0f, 5.0f, 5.0f, 0.7f);
    g.drawEllipse(static_cast<float>(getWidth() - 15), 10.0f, 5.0f, 5.0f, 0.7f);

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

void MidiCapAudioProcessorEditor::resized()
{
    titleLabel.setBounds(20, 9, 190, 21);
    stateLabel.setBounds(36, 43, 365, 20);
    detailLabel.setBounds(24, 65, 275, 22);
    formatLabel.setBounds(287, 65, 125, 22);

    armButton.setBounds(18, 111, 112, 45);
    clearButton.setBounds(140, 111, 112, 45);
    dragButton.setBounds(262, 111, 160, 45);
}

void MidiCapAudioProcessorEditor::timerCallback()
{
    refreshControls();
}

void MidiCapAudioProcessorEditor::refreshControls()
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

void MidiCapAudioProcessorEditor::beginMidiDrag()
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
