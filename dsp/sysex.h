/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
// This codec reads and writes the unit's preset, panel and bank dumps.
// A dump packs two 8-bit bytes into three SysEx bytes: 00XXXX XXXXYY YYYYYY.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SP_PRESET_SIZE 113
#define SP_NAME_LEN 13
#define SP_BANK_PRESETS 100
#define SP_BANK_BLOCKS 101           // the 100 presets and the unit's CALIBRATION block
#define SP_HEADER_MAX 222            // the full bank format's header
#define SP_SINGLE_SIZE 193
#define SP_BANK_SIZE 17346
#define SP_REQUEST_SIZE 17

typedef struct { uint8_t b[SP_PRESET_SIZE]; } sp_preset_t;

enum { SP_NONE, SP_PRESET, SP_PANEL, SP_BANK };

typedef struct {
    int kind;
    int blocks;                      // 1, or SP_BANK_BLOCKS
    int header_len;
    uint8_t header[SP_HEADER_MAX];   // the bytes before 00 01, unchanged
    sp_preset_t preset[SP_BANK_BLOCKS];
} sp_dump_t;

// Reads one SysEx message. Returns the dump's kind, or SP_NONE.
int sp_parse(const uint8_t *msg, size_t len, sp_dump_t *out);
// Returns the message's length, or 0 when cap is too small.
size_t sp_write(const sp_dump_t *d, uint8_t *out, size_t cap);
// Makes a preset dump for slot 0..99, or a panel dump for slot -1.
// The model and version come from sp_unit_id.
void sp_single(sp_dump_t *d, const sp_preset_t *p, int slot, uint8_t model, const uint8_t version[2]);
void sp_unit_id(const sp_dump_t *d, uint8_t *model, uint8_t version[2]);
// For SP_PRESET, slot is the preset (0..99).
void sp_request(uint8_t out[SP_REQUEST_SIZE], int kind, int slot);

// A knob is a 12-bit value, inverted, in the top 12 bits of two bytes.
enum {
    SP_MOD_RATE, SP_MOD_AMOUNT, SP_MOD_SRC, SP_MOD_DST, SP_MOD_SRC5, SP_MOD_SRC6, SP_MOD_DST2, SP_LFO_KB_TRIG,
    SP_OSC1_OCT, SP_OSC1_WAVE, SP_OSC1_LEVEL, SP_OSC2_OCT, SP_OSC2_WAVE, SP_OSC2_LEVEL, SP_OSC2_FREQ, SP_SYNC,
    SP_GLIDE_RATE, SP_GLIDE_ON, SP_GLIDE_LEGATO,
    SP_CUTOFF, SP_RESONANCE, SP_KB_AMOUNT, SP_EG_AMOUNT, SP_OVERLOAD, SP_POLES,
    SP_FLT_A, SP_FLT_D, SP_FLT_S, SP_FLT_R, SP_VOL_A, SP_VOL_D, SP_VOL_S, SP_VOL_R, SP_EG_RELEASE,
    SP_FLT_SENS, SP_VOL_SENS, SP_LEGATO, SP_KB_PRIORITY, SP_PB_UP, SP_PB_DOWN, SP_SCALE,
    SP_ARP_CLOCK, SP_ARP_DIV, SP_ARP_GATE, SP_ARP_OCTAVES, SP_ARP_PATTERN, SP_ARP_MODE,
    SP_POT_MOD_CC, SP_POT_OSC_CC, SP_POT_FLT_CC, SP_POT_EG_CC, SP_POT_MOD_SRC, SP_POT_OSC_SRC, SP_POT_FLT_SRC,
    SP_POT_EG_SRC, SP_NUMBER,
    SP_NFIELD
};
typedef struct {
    const char *name;
    uint8_t byte, hi, lo;            // the bits, or the top bits of a two-byte field
    uint8_t byte2, hi2, lo2;         // the low bits of a two-byte field (byte2 is 0 if none)
    uint8_t inverted;
    uint16_t max;                    // the editors' and the manual's largest value
} sp_field_t;
extern const sp_field_t SP_FIELDS[SP_NFIELD];

int sp_get(const sp_preset_t *p, int field);
void sp_set(sp_preset_t *p, int field, int value);
void sp_name(const sp_preset_t *p, char out[SP_NAME_LEN + 1]);
// The characters a name can hold, in stored order.
extern const char SP_ALPHABET[];
// Characters outside SP_ALPHABET become spaces.
void sp_set_name(sp_preset_t *p, const char *name);

#ifdef __cplusplus
}
#endif
