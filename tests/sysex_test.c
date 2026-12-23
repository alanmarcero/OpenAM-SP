/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (OpenAM-SP) */
// Tests the SysEx codec against the owner's bank.
//   cc -O2 -Wall -o sysex_test sysex_test.c ../dsp/sysex.c && ./sysex_test ../presets/Alan-M_Slim_Phatty_Rev1.syx
#include "../dsp/sysex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
enum { ALPHABET_SIZE = 73 };
#define CHECK(cond, ...)                                                                                      \
    do {                                                                                                      \
        if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
    } while (0)

static uint8_t file[SP_BANK_SIZE + 1];
static sp_dump_t bank, other;
static uint8_t out[SP_BANK_SIZE + 64];

static void test_bank_round_trip(size_t len)
{
    CHECK(len == SP_BANK_SIZE, "the bank file has %zu bytes", len);
    CHECK(sp_parse(file, len, &bank) == SP_BANK, "the bank parses");
    CHECK(bank.blocks == SP_BANK_BLOCKS && bank.header_len == SP_HEADER_MAX, "blocks %d, header %d", bank.blocks,
          bank.header_len);
    const size_t written = sp_write(&bank, out, sizeof out);
    CHECK(written == len && memcmp(out, file, len) == 0, "the bank comes out byte for byte (%zu bytes)", written);
}

static void test_bank_contents(void)
{
    char name[SP_NAME_LEN + 1];
    for (int i = 0; i < SP_BANK_PRESETS; i++) {
        sp_name(&bank.preset[i], name);
        int outside = 0;
        for (int c = 1; c <= SP_NAME_LEN; c++) outside += bank.preset[i].b[c] >= ALPHABET_SIZE;
        CHECK(outside == 0, "preset %d's name decodes: '%s'", i + 1, name);
        CHECK(sp_get(&bank.preset[i], SP_NUMBER) == i + 1, "preset %d is numbered %d", i + 1,
              sp_get(&bank.preset[i], SP_NUMBER));
        for (int f = 0; f < SP_NFIELD; f++)
            CHECK(sp_get(&bank.preset[i], f) <= SP_FIELDS[f].max, "preset %d: %s = %d is over %d", i + 1,
                  SP_FIELDS[f].name, sp_get(&bank.preset[i], f), SP_FIELDS[f].max);
    }
    sp_name(&bank.preset[SP_BANK_PRESETS], name);
    CHECK(strcmp(name, "CALIBRATION  ") == 0, "block 101 is the CALIBRATION block: '%s'", name);
}

// The unit wrote the CALIBRATION block, so the manual's table of the CA preset (Appendix C) tests the field map.
// The table's WAVE 2048 is left out; the block stores 2880.
static void test_calibration_block(void)
{
    static const struct { int field, value; } CA[] = {
        {SP_MOD_RATE, 0}, {SP_MOD_AMOUNT, 0}, {SP_MOD_SRC, 1}, {SP_MOD_DST, 2}, {SP_OSC1_OCT, 0},
        {SP_OSC1_LEVEL, 4095}, {SP_GLIDE_RATE, 1726}, {SP_SYNC, 0}, {SP_OSC2_OCT, 0}, {SP_OSC2_FREQ, 2048},
        {SP_OSC2_LEVEL, 0}, {SP_CUTOFF, 4095}, {SP_RESONANCE, 0}, {SP_KB_AMOUNT, 2701}, {SP_EG_AMOUNT, 2048},
        {SP_OVERLOAD, 0}, {SP_FLT_A, 0}, {SP_FLT_D, 0}, {SP_FLT_S, 2048}, {SP_FLT_R, 0}, {SP_VOL_A, 0},
        {SP_VOL_D, 0}, {SP_VOL_S, 4095}, {SP_VOL_R, 0}, {SP_POLES, 3}, {SP_EG_RELEASE, 1}, {SP_LEGATO, 0},
        {SP_FLT_SENS, 8}, {SP_MOD_SRC5, 0}, {SP_MOD_SRC6, 0}, {SP_PB_UP, 1}, {SP_PB_DOWN, 1}, {SP_MOD_DST2, 0},
    };
    const sp_preset_t *ca = &bank.preset[SP_BANK_PRESETS];
    for (size_t i = 0; i < sizeof CA / sizeof CA[0]; i++)
        CHECK(sp_get(ca, CA[i].field) == CA[i].value, "the CA preset's %s is %d; the manual says %d",
              SP_FIELDS[CA[i].field].name, sp_get(ca, CA[i].field), CA[i].value);
    CHECK(sp_get(ca, SP_OSC1_WAVE) == 2880 && sp_get(ca, SP_OSC2_WAVE) == 2880, "the CA preset's square wave");
}

static void test_single_and_panel(void)
{
    uint8_t model, version[2];
    sp_unit_id(&bank, &model, version);
    CHECK(model == 0x02 && version[0] == 0x28 && version[1] == 0x05, "the unit's id: %02x %02x %02x", model,
          version[0], version[1]);

    sp_dump_t single;
    sp_single(&single, &bank.preset[41], 7, model, version);
    const size_t len = sp_write(&single, out, sizeof out);
    CHECK(len == SP_SINGLE_SIZE, "a preset dump has %zu bytes", len);
    CHECK(out[3] == 0x05 && out[5] == 7 && out[12] == 0x02 && out[13] == 0x28 && out[14] == 0x05,
          "the preset dump's header: %02x %02x %02x %02x %02x", out[3], out[5], out[12], out[13], out[14]);
    CHECK(sp_parse(out, len, &other) == SP_PRESET, "the preset dump parses");
    CHECK(sp_get(&other.preset[0], SP_NUMBER) == 8, "the preset dump's number is the slot's");
    sp_set(&single.preset[0], SP_NUMBER, sp_get(&bank.preset[41], SP_NUMBER));
    CHECK(memcmp(&other.preset[0].b[1], &bank.preset[41].b[1], SP_PRESET_SIZE - 1) == 0,
          "the preset dump carries the preset");
    const size_t again = sp_write(&other, out + SP_SINGLE_SIZE, sizeof out - SP_SINGLE_SIZE);
    CHECK(again == len && memcmp(out, out + SP_SINGLE_SIZE, len) == 0, "the preset dump comes out byte for byte");

    sp_single(&single, &bank.preset[0], -1, model, version);
    const size_t panel = sp_write(&single, out, sizeof out);
    CHECK(out[3] == 0x04 && out[5] == 0x02, "the panel dump's header: %02x %02x", out[3], out[5]);
    CHECK(sp_parse(out, panel, &other) == SP_PANEL, "the panel dump parses");
    CHECK(memcmp(&other.preset[0], &bank.preset[0], SP_PRESET_SIZE) == 0, "the panel dump carries the preset");
}

static void test_reduced_bank(void)
{
    // A Little Phatty Stage II sends banks with a 20-byte header (dagargo's test files).
    static const uint8_t REDUCED[20] = { 0xF0, 0x04, 0x05, 0x01, 0x03, 0x01, 0, 0, 0, 0, 0, 0, 0, 0x33, 0x05 };
    sp_dump_t reduced = bank;
    reduced.header_len = sizeof REDUCED;
    memcpy(reduced.header, REDUCED, sizeof REDUCED);
    const size_t len = sp_write(&reduced, out, sizeof out);
    CHECK(len == 17144, "a reduced bank has %zu bytes", len);
    CHECK(sp_parse(out, len, &other) == SP_BANK && other.header_len == 20, "the reduced bank parses");
    CHECK(memcmp(other.preset, bank.preset, sizeof bank.preset) == 0, "the reduced bank carries the presets");
}

static void test_requests(void)
{
    static const uint8_t PANEL[SP_REQUEST_SIZE] = { 0xF0, 0x04, 0x05, 0x06, 0x03, [SP_REQUEST_SIZE - 1] = 0xF7 };
    static const uint8_t PRESET[SP_REQUEST_SIZE] = { 0xF0, 0x04, 0x05, 0x06, 0x04, 99, [SP_REQUEST_SIZE - 1] = 0xF7 };
    static const uint8_t BANK[SP_REQUEST_SIZE] = { 0xF0, 0x04, 0x05, 0x06, 0x00, [SP_REQUEST_SIZE - 1] = 0xF7 };
    uint8_t r[SP_REQUEST_SIZE];
    sp_request(r, SP_PANEL, 0);
    CHECK(memcmp(r, PANEL, sizeof r) == 0, "the panel request");
    sp_request(r, SP_PRESET, 99);
    CHECK(memcmp(r, PRESET, sizeof r) == 0, "the preset request");
    sp_request(r, SP_BANK, 0);
    CHECK(memcmp(r, BANK, sizeof r) == 0, "the bank request");
}

static void test_fields(void)
{
    sp_preset_t p = bank.preset[0];
    const uint8_t low_nibble = p.b[76] & 0x0F;
    sp_set(&p, SP_CUTOFF, 1234);
    CHECK(sp_get(&p, SP_CUTOFF) == 1234, "a knob reads back: %d", sp_get(&p, SP_CUTOFF));
    CHECK((p.b[76] & 0x0F) == low_nibble, "a knob keeps its low nibble");
    CHECK(p.b[75] == (uint8_t)~(1234 >> 4), "a knob is stored inverted: %02x", p.b[75]);
    sp_set(&p, SP_LEGATO, 2);
    CHECK(sp_get(&p, SP_LEGATO) == 2 && (p.b[15] & 0x60) == 0x40, "a two-bit field: %02x", p.b[15]);
    CHECK(sp_get(&p, SP_POLES) == sp_get(&bank.preset[0], SP_POLES), "a field leaves its neighbours alone");

    char name[SP_NAME_LEN + 1];
    sp_set_name(&p, "Bass~1");
    sp_name(&p, name);
    CHECK(strcmp(name, "Bass 1       ") == 0, "a name with a character the unit lacks: '%s'", name);
}

static void test_refused(size_t len)
{
    memcpy(out, file, len);
    out[300] |= 0x20;
    CHECK(sp_parse(out, len, &other) == SP_NONE, "a group with its top bits set is refused");
    CHECK(sp_parse(file, len - 1, &other) == SP_NONE, "a cut-off bank is refused");
    static const uint8_t INQUIRY[] = { 0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7 };
    CHECK(sp_parse(INQUIRY, sizeof INQUIRY, &other) == SP_NONE, "another message is not a dump");
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "../presets/Alan-M_Slim_Phatty_Rev1.syx";
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 2; }
    const size_t len = fread(file, 1, sizeof file, f);
    fclose(f);

    test_bank_round_trip(len);
    test_bank_contents();
    test_calibration_block();
    test_single_and_panel();
    test_reduced_bank();
    test_requests();
    test_fields();
    test_refused(len);
    printf(failures ? "%d FAILED\n" : "sysex: all passed\n", failures);
    return failures ? 1 : 0;
}
