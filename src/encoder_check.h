// SPDX-License-Identifier: AGPL-3.0-or-later
// Encoder health: caller owns locking, clock, capture and persistence ordering.
#pragma once
#include <stdint.h>

enum encoder_state { ENCODER_NONE, ENCODER_WORKS, ENCODER_FAILED };
enum encoder_result { ENCODER_OK, ENCODER_REFUSED, ENCODER_STUCK, ENCODER_UNKNOWN };
typedef struct {
    uint32_t firmware;
    uint64_t key;
    enum encoder_state state;
    unsigned refusals, manual, stuck_current, refused_current;
    uint64_t last_refusal;
} encoder_check;

void encoder_check_init(encoder_check *s, uint32_t firmware, uint64_t key);
// Invalidate layout-dependent evidence; retain firmware-valid success and live-run jam safety.
int encoder_check_refresh(encoder_check *s, uint64_t key);
// Key uses core version and CRC of the complete layouts file (zero if missing).
uint64_t encoder_check_key(const char *version, const char *layouts_path);
// Missing/corrupt files leave fresh state. No capture calls or threads in this module.
int encoder_check_load(encoder_check *s, const char *path);
int encoder_check_save(const encoder_check *s, const char *path);
const char *encoder_check_status(const encoder_check *s);
int encoder_check_again(encoder_check *s);
void encoder_check_result(encoder_check *s, enum encoder_result result, uint64_t now);
