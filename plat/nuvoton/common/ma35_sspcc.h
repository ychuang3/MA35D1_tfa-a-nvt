/*
 * Copyright (C) 2020 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef MA35_SSPCC_H
#define MA35_SSPCC_H

#include <stddef.h>
#include <stdint.h>

void ma35_sspcc_init(const void *fdt, size_t dtb_size,
		     const char *compatible, uintptr_t base);

#endif /* MA35_SSPCC_H */
