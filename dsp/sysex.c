/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
// jp-ma's phatty-editor and dagargo's Phatty agree on every position in SP_FIELDS (docs/SYSEX.md).
#include "sysex.h"
#include <string.h>

_Static_assert(sizeof(sp_preset_t) == SP_PRESET_SIZE, "a preset is 113 packed bytes");

// The payload is 00 01 and the presets. The byte count is odd, so the last byte uses two SysEx bytes.
#define PAYLOAD(blocks) (3 * ((2 + SP_PRESET_SIZE * (blocks)) / 2) + 2)
enum { SINGLE_PAYLOAD = PAYLOAD(1), BANK_PAYLOAD = PAYLOAD(SP_BANK_BLOCKS), MAX_BYTES = 2 + SP_PRESET_SIZE * SP_BANK_BLOCKS };

const char SP_ALPHABET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghijklmnopqrstuvwxyz!#$%&()*?@";

#define KNOB(n, b) { n, b, 7, 0, b + 1, 7, 4, 1, 4095 }
#define BITS(n, b, h, l, max) { n, b, h, l, 0, 0, 0, 0, max }
const sp_field_t SP_FIELDS[SP_NFIELD] = {
    [SP_MOD_RATE] = KNOB("MOD RATE", 25),
    [SP_MOD_AMOUNT] = KNOB("MOD AMOUNT", 91),
    [SP_MOD_SRC] = BITS("MOD SOURCE", 16, 2, 0, 5),
    [SP_MOD_DST] = BITS("MOD DESTINATION", 17, 1, 0, 3),
    [SP_MOD_SRC5] = BITS("MOD SOURCE 5", 14, 7, 7, 1),
    [SP_MOD_SRC6] = BITS("MOD SOURCE 6", 14, 6, 6, 1),
    [SP_MOD_DST2] = BITS("MOD DESTINATION 2", 37, 5, 3, 4),
    [SP_LFO_KB_TRIG] = BITS("LFO KB TRIGGER", 111, 2, 1, 2),
    [SP_OSC1_OCT] = BITS("OSC 1 OCTAVE", 18, 1, 0, 3),
    [SP_OSC1_WAVE] = KNOB("OSC 1 WAVE", 61),
    [SP_OSC1_LEVEL] = KNOB("OSC 1 LEVEL", 63),
    [SP_OSC2_OCT] = BITS("OSC 2 OCTAVE", 19, 1, 0, 3),
    [SP_OSC2_WAVE] = KNOB("OSC 2 WAVE", 69),
    [SP_OSC2_LEVEL] = KNOB("OSC 2 LEVEL", 71),
    [SP_OSC2_FREQ] = KNOB("OSC 2 FREQUENCY", 73),
    [SP_SYNC] = BITS("SYNC", 15, 1, 1, 1),
    [SP_GLIDE_RATE] = KNOB("GLIDE RATE", 65),
    [SP_GLIDE_ON] = BITS("GLIDE", 15, 0, 0, 1),
    [SP_GLIDE_LEGATO] = BITS("GLIDE ON LEGATO", 111, 0, 0, 1),
    [SP_CUTOFF] = KNOB("CUTOFF", 75),
    [SP_RESONANCE] = KNOB("RESONANCE", 77),
    [SP_KB_AMOUNT] = KNOB("KB AMOUNT", 79),
    [SP_EG_AMOUNT] = KNOB("EG AMOUNT", 81),
    [SP_OVERLOAD] = KNOB("OVERLOAD", 83),
    [SP_POLES] = BITS("FILTER POLES", 15, 4, 3, 3),
    [SP_FLT_A] = KNOB("FILTER ATTACK", 51),
    [SP_FLT_D] = KNOB("FILTER DECAY", 53),
    [SP_FLT_S] = KNOB("FILTER SUSTAIN", 55),
    [SP_FLT_R] = KNOB("FILTER RELEASE", 57),
    [SP_VOL_A] = KNOB("VOLUME ATTACK", 43),
    [SP_VOL_D] = KNOB("VOLUME DECAY", 45),
    [SP_VOL_S] = KNOB("VOLUME SUSTAIN", 47),
    [SP_VOL_R] = KNOB("VOLUME RELEASE", 49),
    [SP_EG_RELEASE] = BITS("EG RELEASE", 36, 0, 0, 1),
    [SP_FLT_SENS] = BITS("VELOCITY TO FILTER", 14, 5, 1, 16),
    [SP_VOL_SENS] = BITS("VELOCITY TO AMP", 36, 4, 1, 15),
    [SP_LEGATO] = BITS("LEGATO", 15, 6, 5, 2),
    [SP_KB_PRIORITY] = BITS("KB PRIORITY", 37, 7, 6, 3),
    [SP_PB_UP] = BITS("PITCH BEND UP", 36, 7, 5, 6),
    [SP_PB_DOWN] = BITS("PITCH BEND DOWN", 37, 2, 0, 6),
    [SP_SCALE] = BITS("SCALE", 112, 5, 0, 32),
    [SP_ARP_CLOCK] = BITS("ARP CLOCK SOURCE", 39, 2, 1, 2),
    [SP_ARP_DIV] = BITS("ARP CLOCK DIVISION", 109, 4, 0, 22),
    [SP_ARP_GATE] = BITS("ARP GATE LENGTH", 110, 1, 0, 3),
    [SP_ARP_OCTAVES] = BITS("ARP OCTAVES", 40, 2, 0, 6),
    [SP_ARP_PATTERN] = BITS("ARP PATTERN", 40, 4, 3, 2),
    [SP_ARP_MODE] = BITS("ARP MODE", 40, 6, 5, 2),
    [SP_POT_MOD_CC] = BITS("POT MAP MOD CC", 27, 7, 0, 127),
    [SP_POT_OSC_CC] = BITS("POT MAP OSC CC", 29, 7, 0, 127),
    [SP_POT_FLT_CC] = BITS("POT MAP FILTER CC", 31, 7, 0, 127),
    [SP_POT_EG_CC] = BITS("POT MAP EG CC", 33, 7, 0, 127),
    [SP_POT_MOD_SRC] = BITS("POT MAP MOD SOURCE", 35, 1, 0, 2),
    [SP_POT_OSC_SRC] = BITS("POT MAP OSC SOURCE", 35, 3, 2, 2),
    [SP_POT_FLT_SRC] = BITS("POT MAP FILTER SOURCE", 35, 5, 4, 2),
    [SP_POT_EG_SRC] = BITS("POT MAP EG SOURCE", 35, 7, 6, 2),
    [SP_NUMBER] = BITS("PRESET NUMBER", 0, 6, 0, 100),
};

int sp_parse(const uint8_t *msg, size_t len, sp_dump_t *out)
{
    static const int KIND_OF_COMMAND[6] = { SP_NONE, SP_BANK, SP_NONE, SP_NONE, SP_PANEL, SP_PRESET };
    if (len < 8 || msg[0] != 0xF0 || msg[1] != 0x04 || msg[2] != 0x05 || msg[4] != 0x03 || msg[len - 1] != 0xF7)
        return SP_NONE;
    const int kind = msg[3] < 6 ? KIND_OF_COMMAND[msg[3]] : SP_NONE;
    const int blocks = kind == SP_BANK ? SP_BANK_BLOCKS : 1;
    const size_t payload = kind == SP_BANK ? BANK_PAYLOAD : SINGLE_PAYLOAD;
    if (kind == SP_NONE || len < payload + 7 || len - 1 - payload > SP_HEADER_MAX) return SP_NONE;
    const size_t header = len - 1 - payload;
    for (size_t i = 1; i < header; i++)
        if (msg[i] > 0x7F) return SP_NONE;

    // The unit sets a group's top two bits to zero, and the bits after the last byte.
    // sp_write cannot reproduce other dumps.
    uint8_t in[MAX_BYTES];
    const uint8_t *s = msg + header;
    const int n = 2 + SP_PRESET_SIZE * blocks;
    for (int i = 0; i + 1 < n; i += 2, s += 3) {
        if (s[0] > 0x0F || s[1] > 0x3F || s[2] > 0x3F) return SP_NONE;
        in[i] = (uint8_t)(s[0] << 4 | s[1] >> 2);
        in[i + 1] = (uint8_t)((s[1] & 3) << 6 | s[2]);
    }
    if (s[0] > 0x0F || (s[1] & 0x43) != 0) return SP_NONE;
    in[n - 1] = (uint8_t)(s[0] << 4 | s[1] >> 2);
    if (in[0] != 0 || in[1] != 1) return SP_NONE;

    out->kind = kind;
    out->blocks = blocks;
    out->header_len = (int)header;
    memcpy(out->header, msg, header);
    memcpy(out->preset, in + 2, (size_t)SP_PRESET_SIZE * (size_t)blocks);
    return kind;
}

size_t sp_write(const sp_dump_t *d, uint8_t *out, size_t cap)
{
    const size_t len = (size_t)d->header_len + (d->blocks == 1 ? SINGLE_PAYLOAD : BANK_PAYLOAD) + 1;
    if (len > cap) return 0;
    memcpy(out, d->header, (size_t)d->header_len);

    uint8_t in[MAX_BYTES];
    const int n = 2 + SP_PRESET_SIZE * d->blocks;
    in[0] = 0;
    in[1] = 1;
    memcpy(in + 2, d->preset, (size_t)SP_PRESET_SIZE * (size_t)d->blocks);
    uint8_t *s = out + d->header_len;
    for (int i = 0; i + 1 < n; i += 2, s += 3) {
        s[0] = in[i] >> 4;
        s[1] = (uint8_t)((in[i] & 0x0F) << 2 | in[i + 1] >> 6);
        s[2] = in[i + 1] & 0x3F;
    }
    s[0] = in[n - 1] >> 4;
    s[1] = (uint8_t)((in[n - 1] & 0x0F) << 2);
    out[len - 1] = 0xF7;
    return len;
}

void sp_single(sp_dump_t *d, const sp_preset_t *p, int slot, uint8_t model, const uint8_t version[2])
{
    static const uint8_t HEADER[19] = { 0xF0, 0x04, 0x05, 0x05, 0x03 };
    const int is_panel = slot < 0;
    d->kind = is_panel ? SP_PANEL : SP_PRESET;
    d->blocks = 1;
    d->header_len = sizeof HEADER;
    memcpy(d->header, HEADER, sizeof HEADER);
    d->header[3] = is_panel ? 0x04 : 0x05;
    d->header[5] = is_panel ? model : (uint8_t)slot;
    d->header[12] = model;
    d->header[13] = version[0];
    d->header[14] = version[1];
    d->preset[0] = *p;
    if (!is_panel) sp_set(&d->preset[0], SP_NUMBER, slot + 1);
}

void sp_unit_id(const sp_dump_t *d, uint8_t *model, uint8_t version[2])
{
    *model = d->kind == SP_BANK ? d->header[5] : d->header[12];
    version[0] = d->header[13];
    version[1] = d->header[14];
}

void sp_request(uint8_t out[SP_REQUEST_SIZE], int kind, int slot)
{
    static const uint8_t COMMAND[] = { [SP_BANK] = 0x00, [SP_PANEL] = 0x03, [SP_PRESET] = 0x04 };
    memset(out, 0, SP_REQUEST_SIZE);
    out[0] = 0xF0;
    out[1] = 0x04;
    out[2] = 0x05;
    out[3] = 0x06;
    out[4] = COMMAND[kind];
    if (kind == SP_PRESET) out[5] = (uint8_t)slot;
    out[SP_REQUEST_SIZE - 1] = 0xF7;
}

int sp_get(const sp_preset_t *p, int field)
{
    const sp_field_t *f = &SP_FIELDS[field];
    const int top_bits = f->hi - f->lo + 1;
    const int low_bits = f->byte2 ? f->hi2 - f->lo2 + 1 : 0;
    const int top = p->b[f->byte] >> f->lo & ((1 << top_bits) - 1);
    const int low = f->byte2 ? p->b[f->byte2] >> f->lo2 & ((1 << low_bits) - 1) : 0;
    const int raw = top << low_bits | low;
    if (!f->inverted) return raw;
    return ~raw & ((1 << (top_bits + low_bits)) - 1);
}

void sp_set(sp_preset_t *p, int field, int value)
{
    const sp_field_t *f = &SP_FIELDS[field];
    const int top_bits = f->hi - f->lo + 1;
    const int low_bits = f->byte2 ? f->hi2 - f->lo2 + 1 : 0;
    const unsigned raw = f->inverted ? ~(unsigned)value : (unsigned)value;
    const unsigned top_mask = ((1u << top_bits) - 1) << f->lo;
    p->b[f->byte] = (uint8_t)((p->b[f->byte] & ~top_mask) | ((raw >> low_bits) << f->lo & top_mask));
    if (!f->byte2) return;

    // Keep the knob's low nibble: its meaning is not known.
    const unsigned low_mask = ((1u << low_bits) - 1) << f->lo2;
    p->b[f->byte2] = (uint8_t)((p->b[f->byte2] & ~low_mask) | (raw << f->lo2 & low_mask));
}

void sp_name(const sp_preset_t *p, char out[SP_NAME_LEN + 1])
{
    for (int i = 0; i < SP_NAME_LEN; i++) {
        const int c = p->b[1 + i] & 0x7F;
        out[i] = c < (int)sizeof SP_ALPHABET - 1 ? SP_ALPHABET[c] : '?';
    }
    out[SP_NAME_LEN] = 0;
}

void sp_set_name(sp_preset_t *p, const char *name)
{
    const size_t len = strlen(name);
    for (int i = 0; i < SP_NAME_LEN; i++) {
        const char *at = (size_t)i < len && name[i] ? strchr(SP_ALPHABET, name[i]) : NULL;
        p->b[1 + i] = (uint8_t)((p->b[1 + i] & 0x80) | (at ? at - SP_ALPHABET : 0));
    }
}
