// SPDX-License-Identifier: AGPL-3.0-or-later
// Host unit tests for capture_layout_def.h, capture/layouts.json, and src/capture_layouts.c.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "capture_layout_def.h"
#include "capture_layouts.h"

// Stubs for http_get_url and log_msg so this test links cleanly without TLS/mbedTLS.
#include "http.h"
#include "log.h"
int http_get_url(const char *url, int (*allowed)(const char *host), unsigned long long limit,
                 http_sink sink, void *user)
{
    (void)url; (void)allowed; (void)limit; (void)sink; (void)user;
    return -1;
}
void log_printf(const char *fmt, ...) { (void)fmt; }

// Reference legacy build_config() for byte-for-byte equivalence checks against capture/layouts.json.
static void ref_put32(uint8_t *p, size_t at, uint32_t n) { memcpy(p + at, &n, 4); }
static void ref_put64(uint8_t *p, size_t at, uint64_t n) { memcpy(p + at, &n, 8); }
static size_t ref_build_config(uint8_t *p, int shift, uint32_t mode,
                               uint32_t selector, uint32_t fps_flag, uint32_t bitrate, uint32_t fps)
{
    if (shift == -0xb0) {
        static const struct { size_t at; uint64_t size; } h0403[] = {
            {0x00, 0x230}, {0x08, 0x28}, {0x30, 0x48}, {0x38, 0x18}, {0x50, 0x10},
            {0x78, 0x18}, {0x90, 0x68}, {0x98, 0x20}, {0xb8, 0x18}, {0xd0, 0x10},
            {0xe0, 0x18}, {0x148, 0xe8}, {0x150, 0x40}, {0x190, 0x88}, {0x220, 0x10}
        };
        memset(p, 0, CAP_RECORD_CAPACITY);
        for (unsigned i = 0; i < sizeof h0403 / sizeof *h0403; i++)
            ref_put64(p, h0403[i].at, h0403[i].size);
        ref_put32(p, 0x14, 2); ref_put32(p, 0x18, selector); ref_put32(p, 0x1c, fps_flag);
        ref_put32(p, 0x28, 180); ref_put32(p, 0x84, fps * 10);
        ref_put32(p, 0xa0, bitrate); ref_put32(p, 0xa4, bitrate);
        ref_put32(p, 0xa8, (uint32_t)((uint64_t)bitrate * 1001 / (fps * 1000u)));
        ref_put32(p, 0x218, mode); ref_put32(p, 0x21c, 2);
        ref_put32(p, 0x228, 1); p[0x22c] = 1;
        return 0x230;
    }
    static const struct { size_t at; uint64_t size; } headers[] = {
        {0, 0x2e0}, {8, 0x28}, {0x30, 0x58}, {0x38, 0x18}, {0x50, 0x10}, {0x88, 0x30},
        {0xb8, 0xe0}, {0xc0, 0x20}, {0xe0, 0x20}, {0x100, 0x20}, {0x120, 0x18},
        {0x1e8, 0xf8}, {0x1f0, 0x28}, {0x218, 0x88}, {0x2a8, 0x10}
    };
    memset(p, 0, CAP_RECORD_CAPACITY);
    for (unsigned i = 0; i < sizeof headers / sizeof *headers; i++) {
        size_t at = headers[i].at;
        if (shift < 0 && at > 0xb8 && at < 0x198) continue;
        ref_put64(p, at >= 0x198 ? (size_t)((ptrdiff_t)at + shift) : at,
                  at == 0 || at == 0xb8 ? (uint64_t)((int)headers[i].size + shift) : headers[i].size);
    }
    ref_put32(p, 0x14, 2); ref_put32(p, 0x18, selector); ref_put32(p, 0x1c, fps_flag);
    ref_put32(p, 0x28, 180); ref_put32(p, 0x94, fps * 10);
    if (shift >= 0) {
        ref_put32(p, 0xc8, bitrate); ref_put32(p, 0xcc, bitrate);
        ref_put32(p, 0xd0, (uint32_t)((uint64_t)bitrate * 1001 / (fps * 1000u)));
    } else {
        uint32_t qp = bitrate >= 20000000u ? 21 : bitrate >= 12000000u ? 24 : bitrate >= 8000000u ? 27 : 30;
        size_t at = shift == -0x20 ? 0xac : 0xc4;
        ref_put32(p, at, qp); ref_put32(p, at + 4, qp + 4);
    }
    ref_put32(p, (size_t)(0x2a0 + shift), mode); ref_put32(p, (size_t)(0x2a4 + shift), 2);
    ref_put32(p, (size_t)(0x2b0 + shift), 1); p[0x2b4 + shift] = 1;
    return (size_t)(0x2e0 + shift);
}

static char *read_entire_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    assert(f != NULL);
    assert(fseek(f, 0, SEEK_END) == 0);
    long sz = ftell(f);
    assert(sz > 0);
    rewind(f);
    char *buf = malloc((size_t)sz + 1);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)sz, f) == (size_t)sz);
    fclose(f);
    buf[sz] = 0;
    *out_len = (size_t)sz;
    return buf;
}

static const cap_layout_profile *find_fw(const cap_layout_profile *ps, uint32_t n, uint32_t fw)
{
    for (uint32_t i = 0; i < n; i++)
        if (fw >= ps[i].fw_min && fw <= ps[i].fw_max) return &ps[i];
    return NULL;
}

static const char *mock_body;
static size_t mock_len;
static int mock_calls;
static int mock_fail;
static int mock_fetch(const char *url, char **out_body, size_t *out_len)
{
    (void)url;
    mock_calls++;
    if (mock_fail) return -1;
    char *copy = malloc(mock_len + 1);
    assert(copy != NULL);
    memcpy(copy, mock_body, mock_len);
    copy[mock_len] = 0;
    *out_body = copy;
    *out_len = mock_len;
    return 0;
}

int main(void)
{
    // 1. Validate the real repo capture/layouts.json (non-overlapping ranges, valid bounds,
    //    and byte-for-byte match against legacy build_config across all firmware families).
    size_t json_len = 0;
    char *json = read_entire_file("capture/layouts.json", &json_len);
    cap_layout_profile profiles[CAP_LAYOUTS_MAX_PROFILES];
    uint32_t count = 0;
    assert(capture_layouts_parse_json(json, json_len, profiles, CAP_LAYOUTS_MAX_PROFILES, &count) == 0);
    assert(count >= 4);

    static const struct { uint32_t fw; int shift; uint16_t desc; int verified; } cases[] = {
        {0x04030000u, -0xb0, 0x58, 1},
        {0x09000000u, -0x20, 0x70, 0},
        {0x10200000u, -0x18, 0x70, 1},
        {0x13000040u,  0x00, 0x70, 1},
        {0x13400000u,  0x08, 0x70, 0},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
        const cap_layout_profile *p = find_fw(profiles, count, cases[i].fw);
        assert(p != NULL);
        assert(p->read_desc_size == cases[i].desc);
        assert(((p->flags & CAP_LAYOUT_VERIFIED) != 0) == cases[i].verified);
        uint8_t got[CAP_RECORD_CAPACITY], want[CAP_RECORD_CAPACITY];
        size_t got_sz = cap_layout_build_record(got, sizeof got, p, 0x30, 4, 1, 15000000u, 60);
        size_t want_sz = ref_build_config(want, cases[i].shift, 0x30, 4, 1, 15000000u, 60);
        assert(got_sz == want_sz);
        assert(memcmp(got, want, CAP_RECORD_CAPACITY) == 0);
    }

    // 2. Binary pack / unpack round-trip + CRC32 corruption & truncation rejection.
    uint8_t wire[CAP_LAYOUT_FILE_MAX_BYTES];
    size_t wire_len = 0;
    assert(cap_layout_pack_file(wire, sizeof wire, profiles, count, &wire_len) == 0);
    cap_layout_profile unpacked[CAP_LAYOUTS_MAX_PROFILES];
    uint32_t ucount = 0;
    assert(cap_layout_unpack_file(wire, wire_len, unpacked, CAP_LAYOUTS_MAX_PROFILES, &ucount) == 0);
    assert(ucount == count);
    assert(memcmp(unpacked, profiles, count * sizeof(cap_layout_profile)) == 0);

    // Corrupt a payload byte -> CRC mismatch must fail.
    wire[CAP_LAYOUT_HEADER_WIRE_BYTES + 10] ^= 0x01;
    assert(cap_layout_unpack_file(wire, wire_len, unpacked, CAP_LAYOUTS_MAX_PROFILES, &ucount) != 0);
    wire[CAP_LAYOUT_HEADER_WIRE_BYTES + 10] ^= 0x01;
    // Nothing but the root entry may touch the record's own size (bytes 0-7).
    cap_layout_profile root = profiles[0];
    assert(!cap_layout_validate(&root) && root.u8_count < CAP_LAYOUT_MAX_U8);
    root.u8_writes[root.u8_count++] = (cap_layout_u8){7, 0};
    assert(cap_layout_validate(&root));
    root = profiles[0]; root.selector_off = 4;
    assert(cap_layout_validate(&root));
    root = profiles[0]; root.u64_writes[1].off = 4;
    assert(cap_layout_validate(&root));
    // Truncated -> must fail.
    assert(cap_layout_unpack_file(wire, wire_len - 1, unpacked, CAP_LAYOUTS_MAX_PROFILES, &ucount) != 0);

    // 3. Reject malformed JSON inputs: wrong schema, count mismatch, overlapping ranges, OOB offset.
    const char *bad_schema = "{\"schema\":2,\"profiles\":[]}";
    assert(capture_layouts_parse_json(bad_schema, strlen(bad_schema), profiles, CAP_LAYOUTS_MAX_PROFILES, &count) != 0);
    const char *bad_count = "{\"schema\":1,\"count\":99,\"profiles\":[]}";
    assert(capture_layouts_parse_json(bad_count, strlen(bad_count), profiles, CAP_LAYOUTS_MAX_PROFILES, &count) != 0);
    const char *oob =
        "{\"schema\":1,\"profiles\":[{\"id\":\"oob\",\"fw_min\":\"0x04030000\",\"fw_max\":\"0x0403ffff\","
        "\"config_size\":\"0x230\",\"read_desc_size\":\"0x58\",\"u64\":[[\"0x00\",\"0x230\"],[\"0x22c\",\"0x10\"]],"
        "\"fields\":{\"selector\":\"0x18\",\"fps_flag\":\"0x1c\",\"fps_x10\":\"0x84\",\"output_mode\":\"0x218\","
        "\"rate_mode\":\"bitrate\",\"bitrate_target\":\"0xa0\",\"bitrate_max\":\"0xa4\",\"bitrate_frame\":\"0xa8\"}}]}";
    assert(capture_layouts_parse_json(oob, strlen(oob), profiles, CAP_LAYOUTS_MAX_PROFILES, &count) != 0);
    // Numbers are plain decimal or one 0x prefix and hex digits, nothing strtoull adds to that.
    static const char *const numbers[] = {"0x10", "16", "0x-1", "0x+10", "0x 10", "0x0x10", "0x", "10h", "-1", ""};
    for (unsigned i = 0; i < sizeof numbers / sizeof *numbers; i++) {
        char one[1024];
        snprintf(one, sizeof one,
            "{\"schema\":1,\"profiles\":[{\"id\":\"n\",\"fw_min\":\"0x04030000\",\"fw_max\":\"0x0403ffff\","
            "\"config_size\":\"0x230\",\"read_desc_size\":\"0x58\",\"u64\":[[\"0x00\",\"0x230\"],[\"0x220\",\"%s\"]],"
            "\"fields\":{\"selector\":\"0x18\",\"fps_flag\":\"0x1c\",\"fps_x10\":\"0x84\",\"output_mode\":\"0x218\","
            "\"rate_mode\":\"bitrate\",\"bitrate_target\":\"0xa0\",\"bitrate_max\":\"0xa4\",\"bitrate_frame\":\"0xa8\"}}]}",
            numbers[i]);
        int rc = capture_layouts_parse_json(one, strlen(one), profiles, CAP_LAYOUTS_MAX_PROFILES, &count);
        assert((rc == 0) == (i < 2));
        if (!rc) assert(profiles[0].u64_writes[1].val == 16);
    }
    const char *overlap =
        "{\"schema\":1,\"profiles\":["
        "{\"id\":\"a\",\"fw_min\":\"0x04000000\",\"fw_max\":\"0x04050000\",\"config_size\":\"0x230\",\"read_desc_size\":\"0x58\","
        "\"u64\":[[\"0x00\",\"0x230\"]],\"fields\":{\"selector\":\"0x18\",\"fps_flag\":\"0x1c\",\"fps_x10\":\"0x84\",\"output_mode\":\"0x218\","
        "\"rate_mode\":\"bitrate\",\"bitrate_target\":\"0xa0\",\"bitrate_max\":\"0xa4\",\"bitrate_frame\":\"0xa8\"}},"
        "{\"id\":\"b\",\"fw_min\":\"0x04030000\",\"fw_max\":\"0x04060000\",\"config_size\":\"0x230\",\"read_desc_size\":\"0x58\","
        "\"u64\":[[\"0x00\",\"0x230\"]],\"fields\":{\"selector\":\"0x18\",\"fps_flag\":\"0x1c\",\"fps_x10\":\"0x84\",\"output_mode\":\"0x218\","
        "\"rate_mode\":\"bitrate\",\"bitrate_target\":\"0xa0\",\"bitrate_max\":\"0xa4\",\"bitrate_frame\":\"0xa8\"}}]}";
    assert(capture_layouts_parse_json(overlap, strlen(overlap), profiles, CAP_LAYOUTS_MAX_PROFILES, &count) != 0);

    // 4. Sync fetch + atomic write to temp dir + cooldown behavior.
    char dir[] = "/tmp/cap-layouts-test-XXXXXX";
    assert(mkdtemp(dir) != NULL);
    char bin_path[256];
    snprintf(bin_path, sizeof bin_path, "%s/capture-layouts.bin", dir);
    mock_body = json;
    mock_len = json_len;
    mock_calls = 0;
    mock_fail = 0;
    capture_layouts_set_test_hooks(bin_path, "https://raw.githubusercontent.com/abhi245y/dcord/main/capture/layouts.json", mock_fetch);
    assert(capture_layouts_sync_now() == 0);
    assert(mock_calls == 1);

    size_t bin_len = 0;
    char *bin_data = read_entire_file(bin_path, &bin_len);
    assert(cap_layout_unpack_file((const uint8_t *)bin_data, bin_len, unpacked, CAP_LAYOUTS_MAX_PROFILES, &ucount) == 0);
    assert(ucount >= 4);
    free(bin_data);

    // Cooldown: immediate async refresh after success should be a no-op.
    capture_layouts_refresh_async();
    assert(mock_calls == 1);

    // Failed fetch leaves existing valid bin file intact.
    mock_fail = 1;
    assert(capture_layouts_sync_now() != 0);
    struct stat st;
    assert(stat(bin_path, &st) == 0 && st.st_size == (off_t)bin_len);

    unlink(bin_path);
    assert(rmdir(dir) == 0);
    free(json);
    printf("PASS: capture layouts (layouts.json validation, byte-for-byte record match, CRC/bounds, atomic fetch)\n");
    return 0;
}
