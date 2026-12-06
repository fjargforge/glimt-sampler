# Glimt 1.1.2

## Fixed
- In FL Studio, notes played from the computer keyboard stopped after clicking anything in Glimt: its buttons took the keyboard away from the host. Now no button, switch or value takes the keyboard; Glimt only uses it while you type a value.

## New
- **Solo.** Every slot key now has an **S** next to **M**. Press S (green) to hear that slot alone, and press it again to hear all slots. Solo is for listening only, so it isn't saved in presets or projects. The other slots fade out in a few milliseconds, without a click, and their keys dim.
- **Black rubber buttons** for M and S, the ‹ › arrows and undo / redo: the small buttons you press often, like on old drum machines. M and S sit side by side at the start of each slot key. The M letter is red and the S letter green, so you can tell them apart at a glance.
- **M works on empty slots too.** All four slots now start switched on. A slot you mute stays muted, even when you load a sound into it, and its M shows that.
- **The slot letter lights up** amber while the slot sounds. It replaces the separate lamp, which gives the sample name more room.
- **Copy and paste a value.** Right-click a value and choose *Copy value / Paste value*. This copies Attack from slot A to slot B, for example, and works between Glimt instances too. A value pastes onto the same setting in any slot, or onto another setting with the same unit (time, frequency, %…).
- **Sample names** on the slot keys use the panel's narrow font, so more of the name fits. Hover over a key to see the whole file name.

## Install
Download `Glimt-1.1.2-macOS.zip` or `Glimt-1.1.2-Windows.zip` below, unzip it and copy `Glimt.vst3`:
- macOS: `~/Library/Audio/Plug-Ins/VST3/`
- Windows: `C:\Program Files\Common Files\VST3\`

Then rescan plug-ins in your DAW. If your DAW is open while you replace the plug-in, restart it.

The macOS build is not notarized. If macOS blocks it, run this once in Terminal:
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Glimt.vst3`

To build it yourself, see the README.

## License
AGPL-3.0. Built with JUCE.
