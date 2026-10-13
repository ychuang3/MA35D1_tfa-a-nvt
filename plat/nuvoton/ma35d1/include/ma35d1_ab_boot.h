/*
 * Copyright (C) 2026 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef MA35D1_AB_BOOT_H
#define MA35D1_AB_BOOT_H

#include <common/bl_common.h>

extern int is_fip_backup;

int ma35d1_try_backup_fip(void);
bl_load_info_t *ma35d1_get_bl_image_load_info(void);

#endif /* MA35D1_AB_BOOT_H */
