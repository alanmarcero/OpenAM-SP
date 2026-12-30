# OpenAM-SP changes

The newest first. To release a new version, raise the number in VERSION and put its notes here under
"## <the new number>". After the push to main, auto-release.yml makes the release and the build workflow adds the
downloads.

## 0.3.12
- Add top-level MIDI Learn / MIDI Unlearn items to every parameter right-click menu (plus right-click menu access on the FRONT VALUE encoder, ENTER latch, and MASTER MIDI CC mapping list), an in-editor MIDI Learn status and confirmation banner (Esc or click to cancel), and live learning feedback in the hover info bar.
- Route MIDI Learn and mapped CCs ahead of MPE CC 74 while ignoring Channel Mode Messages (CC 120-127) during MIDI Learn.

## 0.3.11
- Display the plugin version in the bottom-right corner of the hover info bar, clear of hover text and the resize grip.

## 0.3.10
- Default overall polyphony (`VOICES`) to 24 voices while keeping MONO and 4 to 24 voices selectable on the EDIT page.
- Brand the embedded 100-patch bank as `Alan M Bank` (`ALAN M` in the LCD preset menu), replace the `YOURS` section header with `USER PATCHES`, and show it only when user patches exist.
- Skip `LastSessionState` persistence when loaded inside Python helper processes (`python`, `python3*`, `pythonw`).

## 0.3.9
- Pasting a patch from the clipboard updates the compare baseline and clears MIDI CC overrides, and writing a program updates the LCD and toolbar name immediately.
- Fixed Drag MIDI pattern export BPM, widened the `A>B` toolbar button, and refreshed Extended Settings and overlay themes live.
- Direct value entry pre-fills and parses formatted parameter values across all 66 integer and dB parameters, and resetting to default clears active MIDI CC overrides.

## 0.3.8
- Pick the first peak crest within 5% of the maximum in OpenAmSpCompare decay checks so equal oscillator beat crests remain stable across resampled takes.

## 0.3.7
- Include `<iterator>` in `dsp/Engine.cpp` so GCC 15 resolves `std::begin` and `std::end` on fixed voice arrays.

## 0.3.6
- Realtime Quality in Extended Settings defaults to Auto (Panel Quality), so the panel QUALITY button controls oversampling unless 1x, 2x or 4x is chosen as an override.
- Save and Save As in the patch browser write a patch file in the selected user bank folder instead of overwriting slot 00 of OpenAM-SP bank.syx.
- Locking a parameter and changing another patch leaves the dirty dot clear until an unlocked parameter moves, and PRESET compare keeps both locked values and the compare snapshot.

## 0.3.5
- After an edit of the Init Patch, or of a patch opened from another bank in the browser, PRESET plays that patch for the compare. Before, it played and named a bank preset. In a restored session, Revert in the browser goes back to the bank preset.
- The README places the ANALOG unison button on the EDIT page, where it is.
- A PRESET compare keeps the edit's HPF. Before, HPF stayed at 0 when the edit came back.
- Right-click and Alt-click on a toolbar button or the master volume do nothing. Before, they ran the button, moved the volume to the pointer or reset it to 0 dB.

## 0.3.4
- Receive CC 103 for the LFO clock division, as the OS 3.1 CC chart lists it.
- With Arp Gate over 100% in POLY and POLY UNISON, each step now holds only until the next step starts, so earlier voices no longer stay gated.
- With MPE, a note-off from one channel no longer ends a key that another channel holds.
- With a custom tuning, the Extended Settings master tune is applied once (A4 = 442 Hz played 444 Hz before).
- Load Scala .scl files whose description line is empty.
- The SoftClip limiter passes audio below 0.70 of its ceiling unchanged.
- Report a 110 s tail, which covers the longest VOL release and the Post-FX delay, so offline bounces keep the whole ring.
- A keyboard key whose note-off arrives while the host bypasses the plugin no longer stays lit.
- The LIM button stays lit only while the limiter is on.
- Extended Settings no longer shows controls that SP does not read.
- Standalone crash recovery now checks the settings file the app writes, and validator runs no longer overwrite the last-session file.
- Three factory preset names no longer carry a manufacturer name.
- The Guide tab matches what the editor does, and the README lists the CLAP format.
- In the Standalone, Rec WAV records the output and the Metronome clicks (the WAV had no audio and the Metronome was silent before).

## 0.3.3
- Default Unison Model to `Analog (60% detune)`, add front-panel `UNISON ANALOG` button/readout with Body/Vintage presets, and remove manufacturer brand names across UI and docs.
- Lower envelope release floor to `-96.5 dB` for smooth asymptotic fade-out to silence.

## 0.3.2
- Remove bank filename and numeric slot prefixes from factory and multi-preset `.syx` patch names so presets start directly with their category tag (`BA`, `LD`, `PD`, `PLK`, etc.).
- Recognize `PLK ` patch prefixes under the `Pluck` standard category in the patch browser.

## 0.3.0
- Commercial suite upgrade: lock-free RT safety, MIDI/mono fixes, MPE, suite UI, and CLAP format.
- Package CLAP in CI and macOS .pkg, preserve locked master section on state restore, use keyboardState.reset() on panic, and fix WAV overwrite and Linux config path.

## 0.2.3
- Add Little Phatty Stage II-inspired lower keyboard deck (1858 x 790) with 37-key onscreen keyboard (C2-C5), translucent amber-backlit spring-return PITCH wheel, and latching MOD wheel synced with incoming MIDI and host controller messages.

## 0.2.2
- Unify parameter locking across every parameter under a single Right/Alt-click `Lock Param` menu item.
- Add CC Assignment and Value submenus to control right-click menus.

## 0.2.1
- Factory presets: tune off-frequency presets in `Alan-M_Slim_Phatty_Rev1.syx` so every preset plays exact concert pitch (or exact fifth). Fixed `39 BA RunwayGldr` (+6.58 st -> +7.00 st), centered dominant/solo OSC 2 presets (`41 BA Timecp1983` and 6 solo-OSC 2 presets), and tightened heavy two-oscillator detuning on 31 presets to within ~6 cents while keeping `CALIBRATION` and all hard-sync presets untouched.

## 0.2.0
- Variable unison (2 to 24 voices) with OFF, MONO and POLY modes, live unison voice count updates, detune (0 to 50 cents half-spread), alternating constant-power stereo pan spread (0 to 100%), RMS gain compensation and whole-note group stealing over a 96-voice pool.
- Per-voice 12 dB/oct Butterworth high-pass filter (20 Hz to 4 kHz, bypassed at 0) as a vertical slider in the EDIT page's FILTER section; resets to 0 on preset load and MIDI program change while restoring saved DAW project state.
- Dedicated UNISON section on the EDIT page with MIDI CC mapping and LCD readout support for all new controls.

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
