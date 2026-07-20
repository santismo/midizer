# Midizer

Midizer is a compact Logic Pro MIDI FX that transparently captures the MIDI arriving at its input. Put it last in the MIDI FX chain to capture the actual output of Scalizer, Voicizer, Repeatizer, sequencers, and other MIDI processors without relying on Logic's **Record MIDI to Track Here** behavior.

## Use

1. Insert **MIDI FX > Audio Units > Santismo > Midizer** as the last MIDI FX.
2. Open Midizer and click **ARM**.
3. Start Logic playback. Midizer begins at the project transport position and records all MIDI received while playback rolls.
4. Stop Logic. The status changes to **READY TO DRAG**.
5. Drag **DRAG MIDI** to a Logic track. The file begins at the nearest preceding bar, including any leading silence. Its filename and embedded Logic region name contain only a randomized ASCII kaomoji-style face, avoiding Standard MIDI text-encoding artifacts.
6. Click **CLEAR** to discard the take.

Midizer adds zero reported latency and leaves the live MIDI stream unchanged. Standard MIDI Files are beat-based rather than sample-rate-based, so capture timing uses Logic's project tempo and timeline at 30,720 PPQ. The higher resolution keeps the sample-time correction intact when the MIDI file is serialized. The displayed sample rate is read automatically from Logic; no conversion setting is needed.

Capture timestamps re-anchor to Logic's reported PPQ at every render block. This prevents the host's tiny block overlaps or gaps from accumulating into a visible late offset in longer exported regions.

Exported performance events receive a measured Logic drag-import compensation. At 44.1 kHz, Midizer uses the timing profile measured from the raw capture files (about 329–332 samples across 38–165 BPM); other sample rates retain the 250-sample fallback. Tempo changes, time signatures, and the bar-aligned region boundaries remain at their exact project positions.

Midizer re-locks if Logic briefly reports its old playhead position while playback starts. After playback is established, transport cycles or seeks are captured on a monotonic performance clock so events never fold backward in the exported file.

## Download and install (macOS)

1. Download **`Midizer-2.0.0-macOS.zip`** from the [latest release](https://github.com/santismo/midizer/releases/latest).
2. Double-click the download to unpack `Midizer.component`.
3. In Finder, choose **Go > Go to Folder…**, enter `~/Library/Audio/Plug-Ins/Components`, then move `Midizer.component` into that folder. Replace an older Midizer component if Finder asks.
4. Restart Logic Pro. In **Logic Pro > Settings > Plug-in Manager**, find **Santismo: Midizer** and enable it if it is not already enabled.
5. Add it to a track from **MIDI FX > Audio Units > Santismo > Midizer**.

The release build is ad-hoc signed. If macOS blocks the component, move it to the folder above first, then run the following command in Terminal and restart Logic Pro:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Midizer.component
```

## Build from source

Midizer is built with CMake 3.22+ and a local JUCE checkout. Configure the checkout path explicitly, then build and run the timing tests:

```sh
cmake -S . -B build -DJUCE_DIR=/path/to/JUCE
cmake --build build --config Release
ctest --test-dir build --output-on-failure
```

On macOS, a successful Midizer AU build is ad-hoc signed and installed to `~/Library/Audio/Plug-Ins/Components/Midizer.component`.
