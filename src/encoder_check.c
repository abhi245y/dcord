// SPDX-License-Identifier: AGPL-3.0-or-later
#include "encoder_check.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void encoder_check_init(encoder_check *s, uint32_t firmware, uint64_t key)
{
    *s = (encoder_check){.firmware = firmware, .key = key};
}

int encoder_check_refresh(encoder_check *s, uint64_t key)
{
    if (s->key == key) return 0;
    s->key = key;
    if (s->state != ENCODER_WORKS) s->state = ENCODER_NONE;
    s->refusals = s->refused_current = 0;
    s->last_refusal = 0;
    return 1;
}

static uint32_t crc_update(uint32_t crc, const unsigned char *p, size_t n)
{
    while (n--) {
        crc ^= *p++;
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc;
}

uint64_t encoder_check_key(const char *version, const char *layouts_path)
{
    uint32_t version_crc = ~crc_update(~0u, (const unsigned char *)version, strlen(version));
    uint32_t layouts_crc = 0;
    int fd = open(layouts_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd >= 0) {
        struct stat st;
        unsigned char buf[4096];
        uint32_t crc = ~0u;
        ssize_t n = -1;
        if (!fstat(fd, &st) && S_ISREG(st.st_mode)) {
            while ((n = read(fd, buf, sizeof buf)) > 0) crc = crc_update(crc, buf, (size_t)n);
            if (!n) layouts_crc = ~crc;
        }
        close(fd);
    }
    return (uint64_t)version_crc << 32 | layouts_crc;
}

int encoder_check_load(encoder_check *s, const char *path)
{
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return errno == ENOENT ? 0 : -1;
    char buf[128];
    struct stat st;
    ssize_t n = !fstat(fd, &st) && S_ISREG(st.st_mode) ? read(fd, buf, sizeof buf - 1) : -1;
    close(fd);
    if (n <= 0 || n == (ssize_t)(sizeof buf - 1) || memchr(buf, 0, (size_t)n)) return -1;
    buf[n] = 0;
    unsigned fw, state, refusals;
    unsigned long long key;
    char tail;
    if (sscanf(buf, "encoder-check 2 %x %llx %u %u %c", &fw, &key, &state,
               &refusals, &tail) != 4 || state > ENCODER_FAILED || refusals > 2 ||
        (state == ENCODER_FAILED ? refusals != 2 : refusals == 2)) return -1;
    if (!s->firmware || fw != s->firmware) return 0;
    if (key == s->key) {
        s->state = (enum encoder_state)state;
        s->refusals = refusals;
    } else if (state == ENCODER_WORKS) {
        s->state = ENCODER_WORKS; // A real picture remains proof across layout/core changes.
    }
    return 0;
}

int encoder_check_save(const encoder_check *s, const char *path)
{
    if (!s->firmware) return 0;
    char tmp[1024], buf[128];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return -1;
    int n = snprintf(buf, sizeof buf, "encoder-check 2 %08x %016llx %u %u\n", s->firmware,
                     (unsigned long long)s->key, (unsigned)s->state, s->refusals);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (fd < 0) return -1;
    struct stat st;
    int ok = !fstat(fd, &st) && S_ISREG(st.st_mode) && !fchmod(fd, 0600) && !ftruncate(fd, 0);
    size_t off = 0;
    while (ok && off < (size_t)n) {
        ssize_t wrote = write(fd, buf + off, (size_t)n - off);
        if (wrote < 0 && errno == EINTR) continue;
        if (wrote <= 0) ok = 0;
        else off += (size_t)wrote;
    }
    if (ok && fsync(fd)) ok = 0;
    if (close(fd)) ok = 0;
    if (ok && !rename(tmp, path)) return 0;
    unlink(tmp);
    return -1;
}

const char *encoder_check_status(const encoder_check *s)
{
    return s->state == ENCODER_WORKS ? "ok" : s->state == ENCODER_FAILED ? "failed" : "";
}

int encoder_check_again(encoder_check *s)
{
    if (!s->firmware || s->stuck_current) return 0;
    if (s->state == ENCODER_WORKS && !s->refusals) return 0; // once is enough; the button reruns every check
    s->manual = 1;
    return 1;
}

void encoder_check_result(encoder_check *s, enum encoder_result result, uint64_t now)
{
    if (!s->firmware) return;
    if (result == ENCODER_OK) {
        s->state = ENCODER_WORKS;
        s->refusals = s->stuck_current = s->refused_current = 0;
    } else if (result == ENCODER_STUCK) {
        s->stuck_current = 1;
    } else if (result == ENCODER_REFUSED &&
               (!s->refusals || !s->refused_current ||
                (now >= s->last_refusal && now - s->last_refusal >= 600))) {
        if (s->refusals < 2) ++s->refusals;
        s->last_refusal = now;
        s->refused_current = 1;
        if (s->refusals == 2) s->state = ENCODER_FAILED;
    }
}
