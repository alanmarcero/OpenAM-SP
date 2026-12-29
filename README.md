# OpenAM-SP

Clean-room synthesizer plugin modeled on the Slim Phatty, pre-loaded with Alan Marcero's 100-patch Slim Phatty bank. No proprietary firmware or ROM files are required, and the plugin reads and writes native Slim Phatty SysEx dumps.

![OpenAM-SP front panel](docs/screenshots/preview.png)

[Download the latest release](https://github.com/alanmarcero/OpenAM-SP/releases/latest) | [Install with OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager/releases/latest) | [All plugins at alanmarcero.com/plugins](https://alanmarcero.com/plugins)

## Beta status

All plugins in this collection are in beta. The Windows build is the main release target for now; macOS and Linux builds may lag behind. Behavior and layout can change between releases as the engine improves.

## Features

- Dual oscillators with continuous WAVE morphing (triangle through sawtooth and square to narrow pulse), OSC 2 FREQ, and hard SYNC.
- Mixer with OVERLOAD drive, 1-to-4-pole ladder filter, per-voice 12 dB/oct Butterworth high-pass filter (20 Hz to 4 kHz on the EDIT page), filter and volume envelopes with smooth asymptotic release fade-outs through `-96.5 dB`, glide, modulation section (6 sources, 4 destinations plus DESTINATION 2), and arpeggiator.
- 24-voice POLY mode by default under VOICES on the EDIT page (each voice is a full mono signal path), with selectable MONO or 4 to 24 voices in steps of 4.
- Variable unison (2 to 24 voices) in OFF, MONO, and POLY modes with EDIT-page `ANALOG` button/readout in the `UNISON` section, detune (0 to 50 cents half-spread), constant-power stereo pan spread (0 to 100%), RMS gain compensation, and whole-note group stealing over a 96-voice pool.
- EDIT-page **`ANALOG`** unison button (and **Extended Settings → Tuning & Voice → Unison Model**): left-click cycles **Analog (60% detune)** (the default for new instances) → **Analog (full detune)** → **Classic** with live LCD and digital cell readout feedback, and right-click/Alt-click opens quick presets for **Unison Model**, **Unison Body** (steadying the fundamental while backing off when the two oscillators beat against each other and bypassing hard sync), and **Unison Vintage** (per-card voice circuit tolerances). Existing DAW sessions without an explicit `unisonModel` recall **Classic** cleanly.
- Two-page interface: FRONT replicates the Slim Phatty panel with four shared LED-ring encoders, parameter keys, 16x2 LCD, MASTER, PRESET, VALUE, CURSOR, and ENTER. EDIT gives every parameter its own control and readout. Both pages share a 37-key onscreen keyboard (C2-C5) with amber-backlit spring-return PITCH and latching MOD wheels.
- PREV and NEXT step through presets (wrapping and repeating while held). Clicking the LCD opens the full preset list, and the mouse wheel over the LCD steps through presets.
- Right-click or Alt-click any control for Lock Param, CC Assignment, and Value submenus.

## Screenshots

Illuminated FRONT panel with active parameter selections and LCD readout:

![OpenAM-SP illuminated front panel](docs/screenshots/lit.png)

EDIT page showing dedicated controls for oscillators, filter, high-pass slider, envelopes, modulation, unison, and arpeggiator:

![OpenAM-SP EDIT page](docs/screenshots/edit.png)

See [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md) for deterministic snapshot generation instructions.

## Formats and installation

Install automatically with [OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager/releases/latest), or download an archive from [Releases](https://github.com/alanmarcero/OpenAM-SP/releases/latest) and copy the plugin bundle to your system folder:

| Platform | Formats | Standard plugin location |
|---|---|---|
| Windows | VST3, CLAP, Standalone | `C:\Program Files\Common Files\VST3\` and `C:\Program Files\Common Files\CLAP\` |
| macOS | VST3, AU, CLAP, Standalone | `~/Library/Audio/Plug-Ins/VST3/`, `~/Library/Audio/Plug-Ins/Components/` and `~/Library/Audio/Plug-Ins/CLAP/` |
| Linux | VST3, LV2, CLAP, Standalone | `~/.vst3/`, `~/.lv2/` and `~/.clap/` |

User `.syx` patches are read from `Documents/OpenAM-SP/Patches`, and exported banks are saved to `Documents/OpenAM-SP/Banks/`.

## Presets and SysEx

- The factory bank embeds Alan Marcero's 100 presets (`presets/Alan-M_Slim_Phatty_Rev1.syx`, OS 3.12), numbered 00-99. MIDI program change `n` selects preset `n`; user presets start at 100 and bank select (CC 0 and CC 32) reaches past 127.
- User presets load from `.syx` files placed in `Documents/OpenAM-SP/Patches`. Bank dumps add 100 presets; preset and panel dumps add one. IMPORT copies `.syx` files or `.zip` archives into that folder.
- Incoming MIDI SysEx dumps are saved to the user folder; preset and panel dumps also load immediately. AU hosts and the standalone app pass SysEx directly to the plugin. Because VST3 hosts filter SysEx, MIDI PORTS connects the plugin directly to hardware MIDI ports in any format.
- RECEIVE requests the panel or full bank from a connected unit (requires MIDI PORTS).
- WRITE exports a preset dump to `Patches/<NAME>.syx` and writes it into the chosen slot of `Documents/OpenAM-SP/Banks/OpenAM-SP bank.syx`. That bank inherits the CALIBRATION block from the last received unit bank (or the factory bank); receive your unit's bank first before sending a bank back (see [docs/hardware/CHECKLIST.md](docs/hardware/CHECKLIST.md)).
- [docs/SYSEX.md](docs/SYSEX.md) documents the dump format, fields, and unknown bits. `tests/sysex_test.c` verifies byte-for-byte round-trip decode and encode across all 100 factory presets.

## MIDI

- Follows the Slim Phatty OS 3.1 CC chart by default, including 14-bit pairs (LSB on CC + 32 for CCs 1-31).
- Right-click MIDI CC mapping binds any control directly to a controller. A custom mapping overrides the default chart for that CC, moves the sound without touching host automation, and saves with the DAW project.

## Measured, documented, and estimated

- Measured: the factory bank's final block is the unit's CALIBRATION preset. `tests/sysex_test.c` checks 33 values from Appendix C of the manual against that block, which also places the square wave at WAVE 2880.
- Documented: parameter ranges, choices, CC chart, and SysEx layout come from the manual and references in [docs/SYSEX.md](docs/SYSEX.md).
- Estimated: intermediate taper curves and items marked `estimate` in `dsp/Engine.cpp`, including knob tapers, envelope and glide curves, pulse widths past square, modulation destination depths, mod wheel curve, KB AMOUNT, EG AMOUNT, velocity depths, OVERLOAD drive, filter self-oscillation threshold, oscillator drift, and A4 = 440 Hz at 8'.

[docs/hardware/CHECKLIST.md](docs/hardware/CHECKLIST.md) lists the hardware captures and calibration recording (`docs/hardware/calibration.mid`) used by `OpenAmSpCompare` to replace estimates with hardware measurements.

## Building from source

Requires CMake 3.22+ and a C11/C++17 compiler. Formats default to VST3, CLAP, and Standalone, plus AU on macOS and LV2 on Linux (override with `-DOPENAMSP_FORMATS=...`; `-DOPENAM_BUILD_CLAP=OFF` skips CLAP). JUCE 8.0.9 is fetched from GitHub unless `-DOPENAMSP_JUCE_DIR=/path/to/JUCE` is set.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Standalone SysEx and DSP unit tests (no JUCE required):

```bash
cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests
./build-tests/sysex_test presets/Alan-M_Slim_Phatty_Rev1.syx
./build-tests/engine_tests presets/Alan-M_Slim_Phatty_Rev1.syx
```

Headless UI snapshot tool (`-DOPENAMSP_SNAPSHOT=ON`):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPENAMSP_SNAPSHOT=ON
cmake --build build --config Release --target OpenAmSpShot
./build/OpenAmSpShot_artefacts/Release/OpenAmSpShot panel.png 1 1
```

Calibration comparison tool (`-DOPENAMSP_COMPARE=ON`):

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPENAMSP_COMPARE=ON
cmake --build build --config Release --target OpenAmSpCompare
./build/OpenAmSpCompare_artefacts/Release/OpenAmSpCompare docs/hardware/calibration.mid unit-calibration.wav
```

## Documentation

- [docs/SYSEX.md](docs/SYSEX.md): Slim Phatty SysEx dump specification and bit map
- [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md): panel views and `OpenAmSpShot` usage
- [docs/hardware/CHECKLIST.md](docs/hardware/CHECKLIST.md): hardware measurement and calibration guide
- [CHANGES.md](CHANGES.md): version history

## License

Distributed under the **GNU Affero General Public License v3.0 (AGPL-3.0)** — see [LICENSE](LICENSE) and [THIRD_PARTY.md](THIRD_PARTY.md). Bundled UI fonts under `fonts/` are licensed under the SIL Open Font License 1.1 (`fonts/OFL-*.txt`).
