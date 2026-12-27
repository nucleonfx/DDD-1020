# DDD-1020 Dual Delay

A two-channel digital delay plugin with the grit of a mid-1980s rack unit: a 12-bit companded memory with its noise, softened transients, a gently limited bandwidth and warm overload. VST®3 for Windows and macOS, Audio Unit for macOS.

Inspired by the KORG SDD-1200 Sampling Digital Delay, without any affiliation with KORG Inc. The sound was fitted to recordings of a real SDD-1200: its memory, noise, transients, bandwidth, filter, feedback and modulation. It is **not** a component-for-component simulation of the original. New features, such as Dynamic Delay, have been added.

Looking for the clean, modern version? That is [MDD-1020](https://github.com/rutgerockhorst/MDD-1020). The two share the same controls and can load each other's presets.

## Download and install

Get the zip for your system from the [Releases page](https://github.com/rutgerockhorst/DDD-1020/releases).

- **Windows (Windows 10 or later, 64-bit):** copy the `DDD-1020 Dual Delay.vst3` folder to `C:\Program Files\Common Files\VST3`.
- **macOS (10.15 or later, Apple silicon and Intel):** copy `DDD-1020 Dual Delay.vst3` to `~/Library/Audio/Plug-Ins/VST3`. For Logic and GarageBand, copy `DDD-1020 Dual Delay.component` to `~/Library/Audio/Plug-Ins/Components`.

Then rescan plugins in your host. The plugin is not signed or notarised, so macOS blocks it until you run this once in Terminal, for each file you copied:

```
xattr -dr com.apple.quarantine "<path to the .vst3 or .component>"
```

## Using it

![The DDD-1020 window](docs/DDD-1020_window.jpg)

The [manual](docs/DDD-1020_Manual.pdf) explains every control. In short:

- **Two delay units, A and B**, each from 0.5 to 1024 ms: a range selector times a FACTOR dial, with TAP and tempo SYNC.
- **Four routings:** Parallel, Serial, Cross FB (ping-pong) and Open FB (one loop through both units, up to about 2 seconds). Click an output in the diagram to choose what it plays.
- **Modulation** per unit, or linked in phase or out of phase for wide chorus and flanging.
- **23 factory presets**, nine of them from the setting examples in the SDD-1200 owner's manual.
- **Not on the original:** Dynamic Delay (turns the echoes down while you play), tempo sync, tap tempo, three assignable outputs, keys to swap or copy A and B, and keys that tie B to 1.5 or 1.618 times A.

Your own presets are stored in `%APPDATA%\DDD1020\Presets` (macOS: `~/Library/Application Support/DDD1020/Presets`).

## Good to know

- **Tested on Windows only.** The macOS version of this release builds without errors, and earlier versions ran fine on a Mac, but this one has not been tried there yet.
- **Hot signals distort.** The memory starts to clip at about -18 dBFS, as on the hardware. Turn INPUT LEVEL down until the top lamp only just lights on the loudest notes.
- FEEDBACK goes up to 110 %. One unit on its own can then build up into a steady tone; its level is limited. In Cross FB and Open FB the loop always dies away.

## Build it yourself

You need CMake 3.22 or later, Git, and Visual Studio 2022 (Windows, with "Desktop development with C++") or Xcode (macOS). JUCE 8.0.18 is downloaded automatically.

Windows: run `build_windows.bat`. macOS:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target DDD1020_VST3 DDD1020_AU --parallel
```

The plugins appear in `build/DDD1020_artefacts/Release`. The audio engine has its own tests, which need only a C++17 compiler:

```
g++ -std=c++17 -O2 -o engine_test test/engine_test.cpp && ./engine_test
```

[docs/ENGINE.md](docs/ENGINE.md) describes the engine for use in other projects.

## Support

This is a hobby project, shared so that others can use it. I can't promise support or updates. You are welcome to fork it.

## Use of AI

AI tools wrote part of the code and documentation, under my direction.

## Licence

Copyright (C) 2026 Rutger Ockhorst (Nucleon FX). Free software under the [GNU Affero General Public License, version 3 only](LICENSE) (`AGPL-3.0-only`), without any warranty. You may use, change and share it. If you share it, changed or not, you must also offer the source code under the same licence.

[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists the parts by others.

## Credits

Modelled by Rutger @ Nucleon FX. Made with [JUCE](https://juce.com).

KORG and SDD-1200 are trademarks of KORG Inc. This project is not affiliated with or endorsed by KORG Inc. VST is a registered trademark of Steinberg Media Technologies GmbH.
