/*
 * Copyright (C) 2023 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdint.h>

#include <arch_helpers.h>
#include <common/debug.h>
#include <lib/mmio.h>
#include <plat/nuvoton/common/ma35_version_info.h>
#include <plat/arm/common/plat_arm.h>

#include "ma35h0_private.h"

#if (MA35_BL2_VERSION < 0) || (MA35_BL2_VERSION > UINT32_MAX)
#error "BL2 firmware version must fit a nonnegative 32-bit value"
#endif

void bl2_early_platform_setup2(u_register_t arg0 __unused,
				  u_register_t arg1 __unused,
				  u_register_t arg2 __unused,
				  u_register_t arg3 __unused)
{
	/* Initialize the platform config for future decision making */
	ma35h0_config_setup();

	/* There is no verified OTP record on this platform. */
	mmio_write_32(MA35_VERSION_INFO_BASE +
		      MA35_VERSION_INFO_MAGIC_OFFSET, 0U);
	dsbsy();
	mmio_write_32(MA35_VERSION_INFO_BASE +
		      MA35_VERSION_INFO_BL2_OTP_OFFSET, 0U);
	mmio_write_32(MA35_VERSION_INFO_BASE +
		      MA35_VERSION_INFO_FIP_OTP_OFFSET, 0U);
	mmio_write_32(MA35_VERSION_INFO_BASE +
		      MA35_VERSION_INFO_LINUX_OTP_OFFSET, 0U);
	dsbsy();

	ma35h0_ddr_init();

#if MA35_ANTI_ROLLBACK_AB_BOOT
	NOTICE("BL2: version %u\n", (unsigned int)MA35_BL2_VERSION);
	mmio_write_32(MA35_VERSION_INFO_BASE +
		      MA35_VERSION_INFO_BL2_IMAGE_OFFSET, MA35_BL2_VERSION);
	dsbsy();
#endif

	/*
	 * Initialize Interconnect for this cluster during cold boot.
	 * No need for locks as no other CPU is active.
	 */
	ma35h0_interconnect_init();
	/*
	 * Enable coherency in Interconnect for the primary CPU's cluster.
	 */
	ma35h0_interconnect_enable();

}
