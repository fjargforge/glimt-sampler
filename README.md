# Glimt

**A simple four-slot sampler for ambient and dark ambient.** VST3 for macOS and Windows, made by [Fjarg](https://fjarg.bandcamp.com).

Drop a sound in, play it across the keyboard, loop it with a smooth crossfade or freeze it into slowly drifting grains. Up to four sounds layered or split, four LFOs, and a hardware-style panel that stays out of the way.

![Glimt](docs/screenshot.png)

## What it does

- **Four slots, A to D.** Each key has **M** (mute) and **S** (solo), and its letter lights up while the slot sounds. Each one has its own sample and all of its own settings, and they play together. Give each slot a key range and a velocity range to split the keyboard (A on the bass, B on top) or to add a layer that comes in only when you hit harder.
- **Root note found automatically** when a sample is loaded (Root + Cents). Adjust with Tune and Fine, or press DETECT to find it again. TONE plays a reference tone at the note you hold, so you can tune by ear.
- **Loop** with a crossfade (X-fade) or ping-pong, plus **Reverse**. Start, End and the loop points are dragged on the wave and can snap to zero crossings.
- **Scan**, a granular mode. An LFO moves the spot where grains are taken back and forth around a point P, and the pitch still follows the keys. With **Intro** the sample first plays normally, then slows down and freezes into grains at P.
- **Shaping:** ADSR, a low-pass / high-pass filter with its own envelope, Drift (slow wander of pitch and level on every note) and Unison (up to 3 detuned copies spread in stereo).
- **Modulation.** There are four LFOs (sine, triangle, saw, square, random, drift; in Hz or synced to the tempo). Sources also include the modwheel, aftertouch, and three per-note sources: velocity, key and random. Any continuous setting of any slot can be a target. Right-click a value and choose *Modulate with…*. The table on the LFO tab shows every route.
- **MIDI learn** on any value (right-click), pitch bend, sustain pedal, 16 voices per slot.
- **Presets** store the sound settings and the sample paths of all four slots. *Init* is a blank start. When saving you can copy the samples next to the preset, so you can take it to another computer. If samples are moved, Glimt searches for them by name in your samples folder. You can also point to one file by hand, and the rest are found next to it.
- Undo / Redo covers settings, loaded samples and preset changes.

## Controls

| Where | What to do |
|---|---|
| Values | Drag up/down, **Shift** for fine steps, mouse wheel, **double-click** to type, **Alt-click** to reset |
| Wave | Drag **S / E** (bottom) for start and end, **L** (top) for the loop, **P** (top, Scan) for the scan centre. Hold **Shift** to drag without snapping |
| Slot keys | Click to open the slot, **M** to mute it, **S** to hear it alone (click S again to hear all; solo isn't saved). **Right-click** for *Open a sound… / Remove sample / Copy settings / Paste settings* |
| Any value, right-click | *Copy value / Paste value*, *Modulate with…*, remove a route, *MIDI Learn / Forget MIDI* |
| Copy / paste a value | Hover over it and press **Cmd+C / Cmd+V** (Ctrl on Windows). A value pastes onto the same setting in another slot, or onto any setting with the same kind of unit (time, frequency, %…). In REAPER, turn on *Send all keyboard input to plug-in* in the FX window's **+** menu, or REAPER keeps these keys for itself. The right-click menu always works |
| Bare panel, right-click | Window size, samples folder |
| Typing values | `A3`, `C#2` or a note number for notes, `250 ms` or `2 s` for times, `1.5k` for frequencies |

## Building

Ready-made builds for macOS and Windows are on the **Releases** page. To build it yourself: Glimt is built from source with one double-click. Nothing has to be installed by hand except the compiler.

### macOS
1. If you don't have the Xcode Command Line Tools yet, the script will offer to install them.
2. Double-click **Build Glimt.command**. It downloads JUCE once (to `~/Library/Caches/Glimt`), downloads CMake if needed, builds a universal (Apple Silicon + Intel) plug-in and opens `output/` with `Glimt.vst3`.
3. Copy `Glimt.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and rescan in your DAW.

If macOS refuses to open the script, right-click it and choose **Open**.

### Windows
1. Install the free **Build Tools for Visual Studio 2022** (https://visualstudio.microsoft.com/visual-cpp-build-tools/) and tick **Desktop development with C++**.
2. Double-click **Build Glimt (Windows).bat**. It downloads CMake (if needed) and JUCE, builds the plug-in and opens `output\`.
3. Copy the `Glimt.vst3` folder to `C:\Program Files\Common Files\VST3\` and rescan.

The two fonts are downloaded from the Google Fonts repository during the first build. Without internet access Glimt still builds and uses the system font.

### Engine tests
```
cd tests && g++ -std=c++17 -O2 -I../Source engine_test.cpp -o engine_test && ./engine_test
```

## License

Copyright © 2026 Fjarg.

Glimt is free software under the **GNU Affero General Public License v3.0** (see `LICENSE`). It is built with [JUCE](https://juce.com), which is used here under the AGPLv3.

- Fonts: **VT323** and **Barlow Condensed**, SIL Open Font License 1.1.
- Textures: see `Resources/FONTS.txt` for sources and licenses.

Русская версия: [README.ru.md](README.ru.md)
