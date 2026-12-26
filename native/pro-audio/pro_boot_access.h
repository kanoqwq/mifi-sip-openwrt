/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PRO_BOOT_ACCESS_H
#define PRO_BOOT_ACCESS_H
#include <linux/types.h>
ssize_t pro_agdsp_boot_access(ssize_t (*operation)(void *), void *context);
int pro_agdsp_with_power(int (*operation)(void *), void *context);
#endif
