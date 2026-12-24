# The unit's SysEx

This is what OpenAM-SP knows about the hardware's preset format, and where each fact comes from.
The code is `dsp/sysex.c` (the codec) and `dsp/Params.cpp` (the fields as parameters and the CC chart).
`tests/sysex_test.c` checks the codec against the owner's bank.

## Sources

| Name | What it is |
|---|---|
| manual | Slim Phatty user's manual (2011 and 2014 editions) |
| addendum | "Users Manual Addendum, OS v3.1 (671)", June 2011, with the OS 3.1 CC chart |
| transfer | "Transferring presets on a Slim Phatty" (in the owner's zip) |
| jp-ma | phatty-editor by jp-ma (2015), written against a Slim Phatty on OS 3.21: `tools/codegen-fmt.lisp` |
| dagargo | Phatty by dagargo (2017), written against a Little Phatty Stage II: `phatty/preset.py`, `connector.py` |
| firmware | the OS 3.12 (build 680) and OS 3.21 (build 690) update images: their menu strings |
| bank | the owner's bank, `presets/Alan-M_Slim_Phatty_Rev1.syx` (Send All Presets, August 2018) |

A field counts as known when two sources agree on it. No field has a hardware test vector yet;
`docs/hardware/CHECKLIST.md` says how to make them.

## Messages

All dumps start `F0 04 05` (manufacturer `0x04`, Phatty family `0x05`) and end `F7`.

| Message | Bytes | Layout | Sources |
|---|---|---|---|
| preset dump | 193 | `F0 04 05 05 03 <slot 0-99> 00 x6 <model> <build lo> <build hi> 00 x4 <payload 173> F7` | jp-ma, dagargo, bank |
| panel dump | 193 | `F0 04 05 04 03 <model> 00 x6 <model> <build lo> <build hi> 00 x4 <payload 173> F7` | jp-ma, dagargo |
| bank dump, full | 17346 | `F0 04 05 01 03 02 <216 more header bytes> <payload 17123> F7` | bank |
| bank dump, reduced | 17144 | `F0 04 05 01 03 01 00 x7 33 05 00 x5 <payload 17123> F7` | dagargo (a Stage II) |
| bulk dump | bank + 133 | `F0 04 05 03 01 ...` | dagargo; OpenAM-SP does not read it |
| dump request | 17 | `F0 04 05 06 <what> <slot> 00 x10 F7`; what: `00` bank, `02` bulk, `03` panel, `04` preset (slot 0-99) | jp-ma (panel, preset), dagargo (bank, bulk) |
| device inquiry | 6 | `F0 7E 7F 06 01 F7`; reply `F0 7E 7F 06 02 04 00 05 00 01 v1 v2 v3 v4 F7` | dagargo |

The model byte is `01` for a Little Phatty Stage II and `02` for this unit.
The two header bytes after it are the firmware build number, low 7 bits first:

| Bytes | Build | OS | Seen in |
|---|---|---|---|
| `28 05` | 680 | 3.12 | the bank (the firmware 680 image shows "VERS:3.12 680") |
| `32 05` | 690 | 3.21 | jp-ma's dumps (build 690 is OS 3.21) |
| `33 05` | 691 | a Little Phatty OS | dagargo's dumps |

So the owner's unit ran OS 3.12 when it saved the bank.

What the unit does with a dump it receives (transfer):

- A bank dump replaces all 100 presets.
- A preset dump replaces the preset in the slot that is selected on the unit. The slot byte in the dump does not choose it.
- The unit takes SysEx at any time; it needs no menu step to receive.

The manual and transfer describe only dumps sent from the SYSEX MENU (SEND CUR PRESET, SEND CUR PANEL,
SEND ALL PRESETS, SEND BULK DUMP). Whether the unit answers the dump requests above is not confirmed.

## Packing

The payload packs two 8-bit bytes X and Y into three SysEx bytes:

```
0000 X7 X6 X5 X4   0 X3 X2 X1 X0 Y7 Y6   0 0 Y5 Y4 Y3 Y2 Y1 Y0
```

The payload holds the bytes `00 01`, then the presets, 113 bytes each.
The byte count is odd, so the last byte takes a group of two SysEx bytes with Y = 0.
Payload length = 3 x ((2 + 113 n) / 2) + 2: 173 for one preset, 17123 for a bank.
The header is everything before the payload.

A bank holds 101 blocks: presets 1 to 100 and the unit's CALIBRATION block (its name is "CALIBRATION").

The CALIBRATION block is the CA preset that the manual's Appendix C lists, as the unit stores it. It matches every
value in that table except WAVE: the table says 2048, and the block stores 2880 for both oscillators. The CA preset
is a square wave, and a user's CC chart puts the square at CC 89 of 127 (about 2870). So the engine uses 2880 for
the square. `tests/sysex_test.c` checks the table's other 33 values.

The codec refuses a dump whose groups have bits set that the unit always leaves at zero.
Such a dump would not come out byte for byte when written again.

## The preset: 113 bytes

`p<n>` is byte n of the 113. `w<n>` is a knob: a 12-bit value stored inverted in the top 12 bits of bytes n
and n+1, value = ~(p[n] << 4 | p[n+1] >> 4) & 0xFFF. The low nibble of p[n+1] has no known meaning; the codec
keeps it.

Positions: jp-ma and dagargo agree on every field below. Values and meanings: the addendum's CC chart and the
manual's ADVANCED PRESET pages. Units are the manual's; the curves between the end points are estimates
(`dsp/Params.cpp`).

| Bits | Field | Values | Meaning | CC |
|---|---|---|---|---|
| p0[6:0] | number | 1-100 | the preset's slot; the unit shows slots as 00-99 | |
| p1-p13 | name | 13 indices into ` A-Z0-9a-z!#$%&()*?@` | | |
| w25 | MOD (LFO) RATE | 0-4095 | 0.2 to 500 Hz (the spec table says 50 Hz; the text, and "6 Hz at about 11 o'clock", say 500) | 3 |
| w91 | MOD AMOUNT | 0-4095 | the depth the mod wheel reaches | 6 |
| p16[2:0] | MOD SOURCE | 0-5 | TRI, SQR, SAW, RAMP, source 5, source 6 | 68 |
| p17[1:0] | MOD DESTINATION | 0-3 | PITCH, FILTER, WAVE, OSC 2 | 69 |
| p14[7] | MOD SRC 5 | 0-1 | FILT (filter EG), S-H | 104 |
| p14[6] | MOD SRC 6 | 0-1 | OSC2, NOISE | 105 |
| p37[5:3] | MOD DEST2 | 0-4 | OFF, PITCH, FILTER, WAVE, OSC 2 (MOD AMOUNT sets its depth too) | 106 |
| p111[2:1] | LFO KB TRIG | 0-2 | OFF, ON, AUTO | 93 |
| p18[1:0] | OSC 1 OCTAVE | 0-3 | 16', 8', 4', 2' | 74 |
| w61 | OSC 1 WAVE | 0-4095 | triangle, saw, square, narrow pulse | 9 |
| w63 | OSC 1 LEVEL | 0-4095 | 0 to 100% | 15 |
| p19[1:0] | OSC 2 OCTAVE | 0-3 | 16', 8', 4', 2' | 75 |
| w69 | OSC 2 WAVE | 0-4095 | as OSC 1 | 11 |
| w71 | OSC 2 LEVEL | 0-4095 | 0 to 100% | 16 |
| w73 | OSC 2 FREQ | 0-4095 | -7 to +7 semitones (the unit calibrates both ends) | 10 |
| p15[1] | 1-2 SYNC | 0-1 | OFF, ON | 77 |
| w65 | GLIDE RATE | 0-4095 | instant to about 5 s from the lowest C to the highest | 5 |
| p15[0] | GLIDE | 0-1 | OFF, ON | 65 |
| p111[0] | GLIDE (mode) | 0-1 | ON, LEGATO (glide only between overlapping notes) | 94 |
| w75 | CUTOFF | 0-4095 | 20 Hz to 16 kHz | 19, LSB 51 |
| w77 | RESONANCE | 0-4095 | self-oscillates past about 3 o'clock | 21 |
| w79 | KB AMOUNT | 0-4095 | 0 to 100%; 100% moves the cutoff one octave per octave | 22 |
| w81 | EG AMOUNT | 0-4095 | -100% to +100%; zero at 12 o'clock | 27 |
| w83 | OVERLOAD | 0-4095 | 0 to 100%; clipping before and after the filter; +6 dB at 100% | 18 |
| p15[4:3] | FILTER POLES | 0-3 | 1 to 4 poles (6 to 24 dB per octave) | 109 |
| w51, w53, w55, w57 | FILTER A, D, S, R | 0-4095 | A, D, R: 1 ms to 10 s; S: 0 to 100% | 23-26 |
| w43, w45, w47, w49 | VOLUME A, D, S, R | 0-4095 | as the filter EG | 28-31 |
| p36[0] | EGR RELEASE | 0-1 | OFF, ON: the release segment of both EGs | 88 |
| p15[6:5] | GATE | 0-2 | LEG ON (no retrigger), LEG OFF (retrigger from the EG's level), EGR RESET (from zero) | 112 |
| p14[5:1] | FILT SENS | 0-16 | -8 to +8, velocity to cutoff (8 is 0) | 110 |
| p36[4:1] | VOL SENS | 0-15 | velocity to volume | 92 |
| p37[7:6] | KB PRIOR | 0-3 | GLOB, LOW, HIGH, LAST | 111 |
| p36[7:5] | PB UP | 0-6 | 0, +2, +3, +4, +5, +7, +12 semitones | 107 |
| p37[2:0] | PB DN | 0-6 | 0, -2, -3, -4, -5, -7, -12 semitones | 108 |
| p112[5:0] | TUNING SCALE | 0-32 | scale 0-31, 32 = GLOBAL | 113 |
| p39[2:1] | ARP CLK SRC | 0-2 | INT, MIDI, GLOBAL | 114 |
| p109[4:0] | ARP CLK DIV | 0-22 | 1/32 T to 4 WHOLE (22 values), 22 = GLOBAL | 115 |
| p110[1:0] | ARP GATE LEN | 0-3 | 50%, 100%, >100%, GLOBAL | 95 |
| p40[2:0] | ARP OCTAVES | 0-6 | +1, +2, +3, -3, -2, -1, 0 | 116 |
| p40[4:3] | ARP PATTERN | 0-2 | UP, DN, ORDER | 117 |
| p40[6:5] | ARP MODE | 0-2 | LOOP, BACK/FORTH, ONCE | 118 |
| p27, p29, p31, p33 | POT MAP CCs | 0-127 | the CC each edit knob (MOD, OSC, FLT, EGR) sends | |
| p35 | POT MAP sources | 2 bits each | INT, EXT or BOTH per knob (order not confirmed) | |

ARP OCTAVES' stored order comes from dagargo alone. The bank supports it: 99 of the 100 presets store 0, which is
+1, the manual's default for the field.

## Bits with no known meaning

The codec keeps these bits as they came, and an edit changes only its own field's bits.
The values are the bank's.

| Bits | Values in the bank | Notes |
|---|---|---|
| p14[0], p15[7] | always 1 | |
| p20 | 2 (93 presets), 3 (4), 0 (2), 1 (1) | |
| p21[0], p22[3:0], p23[2:0], p24[2:0] | varied | probably the parameter each edit knob selects; jp-ma marks its own mapping of these as broken |
| p38, p39 except [2:1] | p38 00, p39 04 in 94 presets | |
| p40[7] | set in 5 presets | |
| w59, w67 | 1392 (96), 2047 (4) | the firmware's parameter list puts OSC1 OCTAVE and OSC2 OCTAVE here; the values do not follow the octave switches |
| w85, w87 | 2047 in all | the firmware's list puts PITCH and PITCH_WHEEL here |
| w89 | 1011 in all | the firmware's list puts MOD WHEEL here; it may be the value PRESET MWHL (OS 3.12) loads |
| w93, w95 | 2047 in all | the firmware's list puts LFO RATE and ARPRATE here |
| p97 to p106 | p97 7f (88) or 18 (12), p98 ff, p99 to p105 00, p106[0] 1 (90) | |
| p107, p108 | varied | |
| p109[7:5], p110[7:2], p111[7:3], p112[7:6] | p111[7:3] 11000 in most presets | |
| the knobs' low nibbles | varied | |

The firmware's parameter list (ATTACK VOL ... MOD AMOUNT) matches the knob positions w43 to w91 in order, which is
why the table names candidates for w59 to w95.

Presets 5, 12, 44 and 45 share one pattern (p20 3, p38 0b, p39 5d, p40[7] set, p111 00, w59 and w67 2047).
They look like presets that an older OS or an editor wrote.

## The CC chart

OpenAM-SP answers the addendum's OS 3.1 chart, which jp-ma and dagargo also use. The "CC" column above gives
each field's number. For a switch, the chart lists one CC value per choice (for example 0, 43, 86); a value picks
the choice whose listed value is the largest at or below it. Also:

| CC | Meaning |
|---|---|
| 1, LSB 33 | mod wheel |
| 7 | master volume |
| 64 | sustain |
| 90 | arpeggiator on and off (0, 64) |
| 91 | arpeggiator latch (0, 64) |
| 102 | LFO clock source: internal, MIDI (0, 64) |
| 103 | LFO clock division: 1/32 T to 4 WH in steps of 6 (0, 6 ... 126); it sets MOD RATE while LFO SYNC is on |
| 123-127 | all notes off |

The unit always reads CCs 1-31 as 7-bit or as 14-bit pairs (MSB on n, LSB on n + 32; addendum, SEND 14BIT).

The 2014 manual still prints the pre-3.1 chart: 88 KB PRIORITY, 111 EGR RELEASE, 113 ARP ENABLE, 119 ARP LATCH
ENABLE, 4 and 36 ARP CLOCK RATE, 114 INT/LFO/MIDI, and a division table without triplets.
The firmware 680 menus match the 3.1 chart (CLK SRC INT/MIDI/GLOBAL, triplet divisions, no ARP ENABLE page).

## Firmware

| OS (build) | What changed for this format |
|---|---|
| 3.1 (671) | added GLIDE mode, LFO KB TRIG, VOL SENS, per-preset TUNING SCALE, ARP SETUP globals; the CC chart above |
| 3.12 (680) | CC 95 gate length, MIDI IN OMNI, PRESET MWHL |
| 3.2 (685, 689) | ARP SETUP SYNC LOCK (CC 87), POLY voice stealing |
| 3.21 (690) | bug fixes |

OpenAM-SP reads the fields as OS 3.1 to 3.21 store them. A dump from an older OS still reads and writes back byte
for byte, but its newer fields may mean something else. WRITE puts the build number of the dump the sound came
from into the header, and 680 for a sound made in OpenAM-SP.
