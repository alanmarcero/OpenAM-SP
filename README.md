# OpenAM-SP

A monosynth in the spirit of the Moog Slim Phatty. It plays the presets of a real unit and reads and writes the
unit's own SysEx dumps.

Unofficial: not made, endorsed or supported by Moog Music. Built on
[KONSEQUENT 73](https://github.com/swtdr34mz-afk/Konsequent-37) by swtdr34mz (its oscillators, ladder filter,
oversampling and build pipeline).

![OpenAM-SP editor](docs/screenshots/preview.png)

[Download the latest release](https://github.com/alanmarcero/OpenAM-SP/releases/latest) · [Install with OpenVST Manager](https://github.com/alanmarcero/alan-m-OpenVSTManager/releases/latest)

## Beta

All of these plugins are in beta. The macOS and Linux builds may not always be up to date, so the Windows build is the main release target for now. A plugin can change dramatically from one release to the next, but the goal is for each one to keep getting better.

[See the illuminated FRONT and EDIT page screenshots and snapshot instructions.](docs/SCREENSHOTS.md)

## Features

- The unit's voice: two oscillators whose WAVE morphs from triangle through sawtooth and square to a narrow pulse,
  OSC 2 FREQ and SYNC, the mixer with OVERLOAD, the ladder filter with 1 to 4 poles, the filter and volume
  envelopes, glide, the modulation section with its six sources, four destinations and DESTINATION 2, and the
  arpeggiator.
- MONO like the unit, or POLY: 4 to 24 voices in steps of four, each a whole mono voice, as in a POLY chain of units.
  POLY is off by default (VOICES on the EDIT page).
- The panel has two pages. FRONT is the unit's face and works like it: the four shared edit knobs with LED rings,
  the parameter keys, the 16 x 2 LCD, MASTER, PRESET, VALUE, CURSOR and ENTER. EDIT gives every parameter its own
  control with a readout.
- PREV and NEXT step through the presets (they wrap round and repeat while held), a click on the LCD lists every
  preset, and the mouse wheel over the LCD steps.

## Presets and SysEx

- The factory bank is the 100 presets of the owner's unit (`presets/Alan-M_Moog_Phatty_Rev1.syx`, OS 3.12), numbered
  00-99 as the unit shows them. MIDI program change n selects preset n; the user presets follow from 100, and bank
  select (CC 0 and 32) reaches past 127.
- The user presets are every `.syx` file in `Documents/OpenAM-SP/Patches`: a bank dump gives 100 presets, a preset or
  panel dump one. IMPORT copies `.syx` files (or a zip of them) into that folder.
- A dump on the plugin's MIDI input is saved in the folder; a preset or panel dump also plays at once. AU hosts and
  the standalone app pass SysEx to the plugin. VST3 hosts do not, so MIDI PORTS connects the plugin to the unit's
  own MIDI ports in any format.
- RECEIVE asks the unit for its panel or its whole bank (it needs MIDI PORTS).
- WRITE saves the sound as a preset dump, `Patches/<NAME>.syx`, and puts it into the chosen slot of
  `Documents/OpenAM-SP/Banks/OpenAM-SP bank.syx`. Send either file to the unit with a SysEx tool. The bank starts
  from the last bank the plugin received, else from the factory bank, and it carries that bank's CALIBRATION block:
  receive the unit's bank first before you send a bank back (`docs/hardware/CHECKLIST.md`, Part 1).
- `docs/SYSEX.md` describes the dump format, every field and the bits that are still unknown. `tests/sysex_test.c`
  checks that all 100 presets decode and encode again byte for byte.

## MIDI

- The unit's CC chart (OS 3.1) by default, with the 14-bit pairs (LSB on CC + 32 for CCs 1-31).
- MIDI CC mapping as in the Open plugins: right-click a control and pick a controller. A mapping takes its CC away
  from the chart; it moves the sound without touching the host's automation and is saved with the project.

## Measured, documented, estimated

- Measured: the bank's last block is the unit's CALIBRATION preset. The manual lists that preset's values
  (Appendix C), and `tests/sysex_test.c` checks 33 of them against the block. The block also puts the square wave
  at WAVE 2880, near where a user's CC chart puts it (CC 89 of 127).
- Documented: the ranges, the choices, the CC chart and the dump format come from the manual and the sources in
  `docs/SYSEX.md`.
- Estimated: the curves between the ends of each range, and each line marked `estimate` in `dsp/Engine.cpp`. These
  are the knob tapers, the envelope and glide curves, the pulse widths past the square, each modulation
  destination's depth, the mod wheel's curve, KB AMOUNT, EG AMOUNT, the velocity depths, OVERLOAD's drive, the
  point where the filter starts to self-oscillate, the oscillator drift, and A4 = 440 Hz at 8'.

`docs/hardware/CHECKLIST.md` lists the captures and the calibration recording that replace the estimates.
`OpenAmSpCompare` measures that recording against the plugin.

## Building

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
JUCE 8.0.9 comes from GitHub (or `-DOPENAMSP_JUCE_DIR=/path/to/JUCE`).

- The SysEx codec's and the engine's tests, without JUCE:
  ```
  cmake -S tests -B build-tests -DCMAKE_BUILD_TYPE=Release && cmake --build build-tests
  build-tests/sysex_test presets/Alan-M_Moog_Phatty_Rev1.syx
  build-tests/engine_tests presets/Alan-M_Moog_Phatty_Rev1.syx
  ```
- The host check and the panel as a picture: `-DOPENAMSP_SNAPSHOT=ON`, then
  `build/OpenAmSpShot_artefacts/Release/OpenAmSpShot panel.png 1 1` (`docs/SCREENSHOTS.md` has the other views)
- The calibration comparison: `-DOPENAMSP_COMPARE=ON`, then
  `build/OpenAmSpCompare_artefacts/Release/OpenAmSpCompare docs/hardware/calibration.mid unit-calibration.wav`.
  `--self-test docs/hardware/calibration.mid` checks the tool on known signals and on the plugin's own render.

## Licence

MPL-2.0 (LICENSE), as KONSEQUENT 73. Fonts: Fira Sans and Jost, SIL Open Font License (fonts/).
