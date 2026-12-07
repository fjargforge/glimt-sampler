# Glimt 1.3.0

## LFO Depth
- Every LFO has a **Depth** knob next to Rate: how much of it reaches its targets, all its rows at once. Depth can be modulated and automated — put the modwheel (or another LFO) on it and the movement fades in and out. The LFO's little screen draws the curve as tall as Depth.
- 100 % by default, so older projects and presets sound exactly as before.

## Modulation lights up
- **Lamps instead of arcs.** When a setting is modulated, the dots of a knob's scale light up like little lamps, from where you set it to where the sound is right now. The dots are bigger, the edge lamp fades in smoothly, and the knob's pointer stays where you set it and glows.
- **Envelope faders** do the same with the ticks beside the slot; the cap stays put and its line glows.
- **Volume and Pan** have a row of lamps along the bottom of their windows. The middle one marks C for Pan and 0 dB for Volume.

## Smoother
- The wave screen now redraws in step with the display, and the modulated scan window glides instead of jumping. The glass over it is drawn once and reused, so the screen costs less.

## Fixes
- Lamps no longer blink as modulation passes through zero, and switch off at once when it stops.

## Install
Download `Glimt-1.3.0-macOS.zip` or `Glimt-1.3.0-Windows.zip` below, unzip it and copy `Glimt.vst3`:
- macOS: `~/Library/Audio/Plug-Ins/VST3/`
- Windows: `C:\Program Files\Common Files\VST3\`

Then rescan plug-ins in your DAW. If your DAW is open while you replace the plug-in, restart it.

The macOS build is not notarized. If macOS blocks it, run this once in Terminal:
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Glimt.vst3`

To build it yourself, see the README.

## License
AGPL-3.0. Built with JUCE.
