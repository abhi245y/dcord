// SPDX-License-Identifier: MIT
// Temporary PS5 14.23 (__kernel_init) shim for ps5-payload-dev/sdk v0.50.
//
// SDK v0.50's crt1.o handles 14.00/14.10/14.20/14.22 and returns -ENOSYS for 14.23
// (0x14230000), even though 14.23 shares the same kernel data offsets. Wrapping
// __kernel_init and __crt_syscall lets __kernel_init take its own 0x14220000 branch
// (initializing every exported global and crt1.o static) while leaving
// kernel_get_fw_version() returning the true 0x1423xxxx value afterward.
// Remove this file and the -Wl,--wrap flags once ps5-payload-dev/sdk adds 0x14230000.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

int __real___kernel_init(void *args);
long __real___crt_syscall(long num, long a1, long a2, long a3, long a4, long a5, long a6);

static int in_kernel_init;
static const uint8_t fw_1422_alias[0x18] = {
    [0x16] = 0x22,
    [0x17] = 0x14,
};

int __wrap___kernel_init(void *args)
{
    in_kernel_init = 1;
    int rc = __real___kernel_init(args);
    in_kernel_init = 0;
    return rc;
}

long __wrap___crt_syscall(long num, long a1, long a2, long a3, long a4, long a5, long a6)
{
    long rc = __real___crt_syscall(num, a1, a2, a3, a4, a5, a6);
    if (in_kernel_init && rc == 0 && num == 0x289 && a1 == 2 && a2 == 8 && a3 != 0) {
        const uint8_t *info = NULL;
        memcpy(&info, (const void *)(uintptr_t)a3, sizeof info);
        if (info) {
            uint16_t fw_hi = 0;
            memcpy(&fw_hi, info + 0x16, sizeof fw_hi);
            if (fw_hi == 0x1423u) {
                const uint8_t *alias = fw_1422_alias;
                memcpy((void *)(uintptr_t)a3, &alias, sizeof alias);
            }
        }
    }
    return rc;
}
