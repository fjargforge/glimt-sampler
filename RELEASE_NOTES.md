# Glimt 1.0.0

The first public release of Glimt, a simple four-slot sampler for ambient and dark ambient (VST3, macOS and Windows).

## Highlights
- Four sample slots that play together, each with its own key and velocity range for splits and layers
- Automatic root-note detection, plus a reference tone for tuning by ear
- Loop with a smooth crossfade or ping-pong, and reverse
- Scan: a granular freeze that keeps following the keys, with an optional intro that slows down into the grains
- ADSR, filter with its own envelope, Drift, Unison
- Four LFOs (free or tempo-synced), modwheel and aftertouch, and per-note velocity / key / random as modulation sources for any setting
- MIDI learn, pitch bend, sustain pedal
- Presets with an Init blank, rename and delete, and an option to copy the samples next to the preset to move it between computers
- Lost samples are found by name in your samples folder
- Undo / Redo for settings, samples and preset changes

## Install
Download `Glimt-1.0.0-macOS.zip` or `Glimt-1.0.0-Windows.zip` below, unzip it and copy `Glimt.vst3`:
- macOS: `~/Library/Audio/Plug-Ins/VST3/`
- Windows: `C:\Program Files\Common Files\VST3\`

Then rescan plug-ins in your DAW.

The macOS build is not notarized. If macOS blocks it, run this once in Terminal:
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Glimt.vst3`

To build it yourself, see the README.

## License
AGPL-3.0. Built with JUCE.
