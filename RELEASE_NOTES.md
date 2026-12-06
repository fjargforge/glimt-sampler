# Glimt 1.2.0

## New look
- **Knobs.** Continuous settings (pitch, filter, Drift, Unison, LFO rate and so on) are now bakelite knobs with a dotted scale. The value is printed under each knob: dim at the default, bright once you change it. When a setting is modulated, an amber arc shows how far it moves. Notes, key and velocity ranges, Volume, Pan and switches stay as windows and buttons.
- **Trays.** Every group of settings sits on its own recessed tray, so the sections read at a glance.
- **Envelope faders.** Attack, Decay, Sustain and Release are four mixer faders in a row, so you see the shape of the envelope at a glance. The cap stays where you set it; when a stage is modulated, its slot glows from inside up to where the sound is now.
- **LFO tab.** Each LFO has one Rate knob. When Sync is on, the same spot shows the note Division instead. In the modulation table, the amount is a horizontal fader with zero in the middle: right for +, left for −.
- **Scan on the wave screen.** Drag the grips in the middle of the scan window's edges to set Range. When Position or Range is modulated, the window glows where it is right now; the dashed box and its grips stay where you set them, so they are easy to catch.
- **Grainy glass** on the wave and LFO screens.

Knobs and faders are dragged like the old values (a fader's cap follows the mouse): up/down (or left/right), **Shift** for fine steps, mouse wheel, double-click to type, **Alt-click** to reset. Presets and automation from 1.1 work unchanged.

## Install
Download `Glimt-1.2.0-macOS.zip` or `Glimt-1.2.0-Windows.zip` below, unzip it and copy `Glimt.vst3`:
- macOS: `~/Library/Audio/Plug-Ins/VST3/`
- Windows: `C:\Program Files\Common Files\VST3\`

Then rescan plug-ins in your DAW. If your DAW is open while you replace the plug-in, restart it.

The macOS build is not notarized. If macOS blocks it, run this once in Terminal:
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Glimt.vst3`

To build it yourself, see the README.

## License
AGPL-3.0. Built with JUCE.
