# Hardware checklist

OpenAM-SP's preset format and sound come from documents and two open-source editors (`docs/SYSEX.md`).
These steps check them against the real unit. None of them blocks the plugin; each one turns an estimate into a
measurement. Do them in any order and send back the files.

## Before you start

1. Back up the unit: MASTER, SYSEX MENU, SEND ALL PRESETS, recorded with SysEx Librarian (Record One).
   Name the file `backup-<date>.syx`.
2. Write down what the unit shows for:
   - the OS version (shown at power-on, "Version X.x", or in SYSTEM UTILITIES)
   - KEYBD PRIORITY
   - ARP SETUP: CLK SRC, CLK DIV, GATE LEN
   - LFO SYNC: CLK SRC, CLK DIV
   - SYSTEM UTILITIES: PRESET MWHL
   - FINE TUNE mode and TUNING SCALE
   - MIDI SETUP: MIDI CH IN, PROGRAM CHANGE SND/RCV
3. Let the unit warm up for 15 minutes before any recording (the manual asks for this).

## Part 1: send one sound and read it back

This checks that the unit accepts OpenAM-SP's files and shows what the unit does with the unknown bits.

1. Select a slot you can overwrite (the backup has the original).
2. In OpenAM-SP, choose INIT and press WRITE. Send the preset file it saves to the unit with SysEx Librarian.
   The unit stores it in the selected slot.
3. On the unit: MASTER, SYSEX MENU, SEND CUR PRESET. Save it as `init-back.syx`.
4. Then SEND CUR PANEL. Save it as `init-panel.syx`.
5. Does the unit play a plain sawtooth with the filter open? Write down yes or no.

WRITE also adds the preset to `Documents/OpenAM-SP/Banks/OpenAM-SP bank.syx`. That bank starts from the last bank
OpenAM-SP received, else from the backup, and it carries that bank's CALIBRATION block. To test the bank file
without old calibration data:

1. Send the unit's bank to OpenAM-SP: MASTER, SYSEX MENU, SEND ALL PRESETS, into the plugin's MIDI input (the
   standalone or an AU), or into the port chosen under MIDI PORTS. OpenAM-SP saves it and WRITE adds to it.
2. WRITE INIT to slot 99.
3. Send the bank file to the unit with SysEx Librarian.
4. Does slot 99 play INIT while the other slots are unchanged? SEND ALL PRESETS again and save it as
   `bank-back.syx`.

RECEIVE sends the request messages that the two editors send. Check that the unit answers them:

1. Under MIDI PORTS, choose the unit's MIDI input and output.
2. RECEIVE, Panel: does the display show "RECEIVED" and the sound's name?
3. RECEIVE, All presets: does it show "BANK RECEIVED"? Write down what happens.

## Part 2: one parameter at a time

Start each capture from the INIT sound of Part 1 (reselect the slot to undo the last change).
Change one parameter, then SEND CUR PANEL. Name the file after the change, for example `cutoff-max.syx`.
For a knob: `-min` fully counterclockwise, `-mid` at 12 o'clock, `-max` fully clockwise.

Most important first:

| Parameter | Captures |
|---|---|
| ADVANCED PRESET, ARPEGGIATOR, OCTAVES | `arp-octaves-m3` ... `arp-octaves-p3` (all 7) |
| ADVANCED PRESET, GATE | `gate-leg-on`, `gate-leg-off`, `gate-reset` |
| ADVANCED PRESET, GLIDE | `glide-mode-on`, `glide-mode-legato` |
| ADVANCED PRESET, LFO KB TRIG | `lfo-trig-off`, `lfo-trig-on`, `lfo-trig-auto` |
| ADVANCED PRESET, FILT SENS | `filt-sens-m8`, `filt-sens-0`, `filt-sens-p8` |
| ADVANCED PRESET, VOL SENS | `vol-sens-0`, `vol-sens-15` |
| ADVANCED PRESET, EGR RELEASE | `egr-release-off`, `egr-release-on` |
| ADVANCED PRESET, MOD SRC 5, MOD SRC 6 | `src5-sh`, `src6-noise` |
| ADVANCED PRESET, MOD DEST2 | `dest2-off`, `dest2-pitch`, `dest2-osc2` |
| ADVANCED PRESET, PB | `pb-up-12`, `pb-dn-0` |
| ADVANCED PRESET, KB PRIOR | `kb-prior-glob`, `kb-prior-low`, `kb-prior-high`, `kb-prior-last` |
| ADVANCED PRESET, ARPEGGIATOR, CLK SRC, CLK DIV, GATE LEN | `arp-clk-int`, `arp-div-1-16`, `arp-gate-100` |
| ADVANCED PRESET, ARPEGGIATOR, PATTERN, MODE | `arp-pattern-order`, `arp-mode-once` |
| PRESET MWHL ON, mod wheel (CC 1) at about half, then STORE | `mwhl-half.syx` (SEND CUR PRESET) |
| MOD SOURCE, MOD DESTINATION (each press) | `mod-src-1` ... `mod-src-6`, `mod-dst-1` ... `mod-dst-4` |
| OSC 1 OCTAVE, OSC 2 OCTAVE | `osc1-oct-16`, `osc1-oct-2`, `osc2-oct-16`, `osc2-oct-2` |
| SYNC, GLIDE ON/OFF | `sync-on`, `glide-on` |
| FILTER POLES | `poles-1` ... `poles-4` |

Then every knob, min, mid and max: LFO RATE, AMOUNT, OSC 1 WAVE, OSC 1 LEVEL, GLIDE RATE, OSC 2 FREQ, OSC 2 WAVE,
OSC 2 LEVEL, CUTOFF, RES, KB, EG, O.L., and ATTACK, DECAY, SUSTAIN, RELEASE of both envelopes.

## Part 3: the calibration recording

`docs/hardware/calibration.mid` plays 14 of the bank's presets. It selects them with program changes 0-99, which the unit numbers 00-99.
For each preset it plays four held notes (C2, C3, C4, C5), a staccato phrase, and where the sound needs it the mod
wheel, a legato glide, or one note at velocities 20, 64 and 127.

1. Restore the bank if Part 1 or 2 changed a slot the file uses (08, 12, 18, 22, 25, 39, 46, 53, 67, 74, 86, 91,
   96, 98).
2. Set PRESET MWHL to OFF, the arpeggiator off, the OCTAVE buttons unlit, and the VOLUME knob at 3 o'clock.
   Note the VOLUME position if you choose another one.
3. Play the file from a DAW to the unit's MIDI input. Record the audio output: one mono WAV, 48 kHz, 24 bit,
   no processing. Start the recording before the file starts.
4. Name it `unit-calibration.wav`.

The comparison tool renders the same file through OpenAM-SP and measures both recordings, per preset:

| Measure | Target |
|---|---|
| pitch of each held note | within 3 cents |
| envelope attack, decay and release times | within 15% |
| filter spectral centroid over time | within 1/3 octave |
| LFO rate (the mod wheel tests) | within 5% |
| glide time | within 15% |

## What to send back

The `.syx` files, `unit-calibration.wav`, and the notes from "Before you start" and Part 1.
