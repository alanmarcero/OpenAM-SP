# OpenAM-SP

A monosynth in the spirit of the Moog Slim Phatty, on a rack front with a preset display. It reads the Slim Phatty's
own SysEx preset dumps.

Unofficial: not made, endorsed or supported by Moog Music. Built on
[KONSEQUENT 73](https://github.com/swtdr34mz-afk/Konsequent-37) by swtdr34mz (its oscillators, ladder filter,
MULTIDRIVE, envelopes, oversampling and build pipeline).

## Building

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
JUCE 8.0.9 comes from GitHub (or `-DOPENAMSP_JUCE_DIR=/path/to/JUCE`).

## Licence

MPL-2.0 (LICENSE), as KONSEQUENT 73. Fonts: Fira Sans and Anonymous Pro, SIL Open Font License (fonts/).
