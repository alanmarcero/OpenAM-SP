#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Alan Marcero (OpenAM-SP)
# Writes docs/hardware/calibration.mid for the unit and the plugin to play (docs/hardware/CHECKLIST.md).
#   python3 tools/make_calibration.py [out.mid]
import struct
import sys

PPQ = 480
BPM = 120
SECOND = PPQ * BPM // 60                      # ticks in one second

# the unit's preset number (00-99) -> the extra tests: 'wheel', 'glide', 'velocity'
PRESETS = [
    (8, ('velocity',)),   # BA EZ 303: resonance, 2 poles, overload
    (12, ('glide',)),     # BA ForkMySaw: glide on, osc 1 at 4'
    (18, ()),             # BA Hell Reser: high resonance, 3 poles
    (22, ()),             # BA Jaguar 64: osc 2 at +7 semitones
    (25, ()),             # BA Kut Krunch: overload at maximum
    (39, ('glide',)),     # BA RunwayGldr: a slow glide
    (46, ('wheel',)),     # LD Always: triangle LFO to pitch, long release
    (53, ('wheel',)),     # LD Buzzsaw: triangle LFO to wave, full sustain
    (67, ()),             # LD Glass City: slow volume and filter attacks
    (74, ('velocity',)),  # LD Kalasik: key tracking, filter EG attack
    (86, ()),             # LD TB303: 1 pole, resonance, overload
    (91, ()),             # PLK AnalogSaw: pluck, mod source 6
    (96, ('wheel',)),     # PLK Syncer: sync, LFO to osc 2
    (98, ()),             # PLK Usurp: 1 pole, second mod destination
]
HELD = [36, 48, 60, 72]                       # C2 C3 C4 C5
PHRASE = [48, 51, 55, 58, 60, 58, 55, 51] * 2
VELOCITY = 100
VELOCITIES = [20, 64, 127]


def timeline():
    """Returns (tick, event bytes, label) for the whole file, in time order."""
    events = []
    t = 0

    def note(at, key, length, label, velocity=VELOCITY):
        events.append((at, bytes([0x90, key, velocity]), label))
        events.append((at + length, bytes([0x80, key, 0]), ''))

    for number, extras in PRESETS:
        events.append((t, bytes([0xB0, 1, 0]), ''))
        events.append((t, bytes([0xC0, number]), 'preset %02d' % number))
        t += SECOND // 2
        for key in HELD:
            note(t, key, 2 * SECOND, 'preset %02d held %d' % (number, key))
            t += 4 * SECOND
        step = SECOND // 8                    # 1/16 notes at 120 BPM, half gate
        for i, key in enumerate(PHRASE):
            note(t + i * step, key, step // 2, 'preset %02d staccato' % number if i == 0 else '')
        t += len(PHRASE) * step + 2 * SECOND
        if 'wheel' in extras:
            note(t, 60, 4 * SECOND, 'preset %02d wheel' % number)
            events.append((t + SECOND, bytes([0xB0, 1, 127]), ''))
            events.append((t + 4 * SECOND, bytes([0xB0, 1, 0]), ''))
            t += 6 * SECOND
        if 'glide' in extras:
            note(t, 48, 2 * SECOND, 'preset %02d glide' % number)
            note(t + SECOND, 60, 2 * SECOND, '')
            t += 5 * SECOND
        if 'velocity' in extras:
            for velocity in VELOCITIES:
                note(t, 48, 3 * SECOND // 2, 'preset %02d velocity %d' % (number, velocity), velocity)
                t += 3 * SECOND
    return sorted(events, key=lambda e: e[0])


def varlen(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.insert(0, 0x80 | (n & 0x7F))
        n >>= 7
    return bytes(out)


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else 'docs/hardware/calibration.mid'
    track = bytearray(varlen(0) + b'\xFF\x51\x03' + (60000000 // BPM).to_bytes(3, 'big'))
    last = 0
    for tick, data, label in timeline():
        if label:
            track += varlen(tick - last) + b'\xFF\x06' + varlen(len(label)) + label.encode()
            last = tick
        track += varlen(tick - last) + data
        last = tick
    track += varlen(0) + b'\xFF\x2F\x00'
    with open(path, 'wb') as f:
        f.write(b'MThd' + struct.pack('>IHHH', 6, 0, 1, PPQ))
        f.write(b'MTrk' + struct.pack('>I', len(track)) + track)
    print('%s: %d presets, %.0f s' % (path, len(PRESETS), last / SECOND))


if __name__ == '__main__':
    main()
