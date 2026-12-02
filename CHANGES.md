# OpenAM-SP changes

The newest first. To release a new version, raise the number in VERSION and put its notes here under
"## <the new number>". After the push to main, auto-release.yml makes the release and the build workflow adds the
downloads.

## 0.1.0
The first version, built on KONSEQUENT 73 (swtdr34mz).

- The unit's voice: two oscillators, the mixer with OVERLOAD, the ladder filter with 1 to 4 poles, two envelopes,
  glide, the modulation section and the arpeggiator. MONO like the unit, or POLY with 4 to 24 voices (off by
  default).
- The factory bank is the 100 presets of the owner's unit, numbered 00-99. Program change n selects preset n.
- Reads the unit's preset, panel and bank dumps from IMPORT, the MIDI input, or the unit's own MIDI ports (MIDI
  PORTS). RECEIVE asks the unit for a dump.
- WRITE saves a preset dump and a bank dump for the unit. No unit has received one yet.
- The unit's CC chart with the 14-bit pairs, and MIDI CC mapping by right-click.
- The panel has two pages: FRONT is the unit's face, and EDIT has a control for every parameter.
