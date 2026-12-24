/*
 * Copyright (C) 2020 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <assert.h>

#include <arch_helpers.h>
#include <string.h>

#include <drivers/arm/sp804_delay_timer.h>
#include <common/desc_image_load.h>
#include <drivers/generic_delay_timer.h>
#include <lib/mmio.h>
#include <plat/arm/common/plat_arm.h>
#include <plat/common/platform.h>
#include <platform_def.h>
#include <common/debug.h>
#include <lib/optee_utils.h>

#include "ma35d1_private.h"
#include <ma35d1_crypto.h>
#include <tsi_cmd.h>
#include <ma35d1_version_info.h>

#if FIP_DE_AES
static __inline unsigned int Swap32(unsigned int val)
{
	return (val<<24) | ((val<<8)&0xff0000) | ((val>>8)&0xff00) | (val>>24);
}


int ma35d1_fip_verify(uintptr_t base, size_t size) {
	int j, k;
	uint32_t status;
	IMAGE_INFO_T *image_info;
	unsigned int shaDigest[8], tmpbuf[8], *ptr;
	unsigned char image[256];
	unsigned int volatile u32SysCfg;
	char *param = (char *)(TSI_PARAM_BASE);

	if (size <= sizeof(IMAGE_INFO_T)) {
		ERROR("Invalid encrypted FIP image size.\n");
		return 1;
	}

	image_info = (IMAGE_INFO_T *)image;
	memcpy(image,(unsigned char *)base+size-sizeof(IMAGE_INFO_T),sizeof(IMAGE_INFO_T));
	u32SysCfg = mmio_read_32(SYS_CHIPCFG);
	if ((u32SysCfg & 0x100) == 0x000)       /* 0: TSI; 1: crypto */
	{
		/* Enable whc0 clock */
		mmio_write_32(CLK_SYSCLK1, (mmio_read_32(CLK_SYSCLK1) | 0x10));
		/* connect with TSI */
		while (1)
		{
			if (TSI_Sync() == 0)
			{
				INFO("TSI Connected\n");
				break;
			}
		}
		/* Use the cache-line aligned TSI buffer for the DMA digest. */
		if (TSI_run_sha(	1,                          /* inswap        */
					1,                          /* outswap       */
					0,                          /* mode_sel      */
					0,                          /* hmac          */
					SHA_MODE_SHA256,            /* mode          */
					0,                          /* keylen (hmac) */
					0,                          /* ks            */
					0,                          /* ks_num        */
					8,                          /* wcnt          */
					(size-sizeof(IMAGE_INFO_T)),	/* data_cnt      */
					base,				/* src_addr      */
					TSI_PARAM_BASE		/* dest_addr     */
					) != 0)
		{
				printf("\nTSI SHA command failed!!\n");
				return 1;
		}

		/* ECC authenticate */
		/* parameters */
		ptr = (unsigned int *)param;
		for (j=7, k=0; j>=0; j--, k++)
			tmpbuf[j] = Swap32(*(ptr+k));
		Reg2Hex(64, tmpbuf, param);

		ptr = (unsigned int *)image_info->signatureR;
		for (j=7, k=0; j>=0; j--, k++)
			tmpbuf[j] = Swap32(*(ptr+k));
		Reg2Hex(64, tmpbuf, (param+1728));

		ptr = (unsigned int *)image_info->signatureS;
		for (j=7, k=0; j>=0; j--, k++)
			tmpbuf[j] = Swap32(*(ptr+k));
		Reg2Hex(64, tmpbuf, (param+2304));

		/* Make CPU-written ECC parameters visible to TSI. */
		flush_dcache_range((uintptr_t)param, TSI_PARAM_SIZE);

		if(TSI_ECC_VerifySignature(0x3, 0x1, 6, 7, ((uint32_t)(uint64_t)(TSI_PARAM_BASE)))!=0)
			return 1;
	} else { /* crypto */

		/* initial crypto engine and ks clock */
		mmio_write_32((TSI_CLK_BASE+0x04),
			    (mmio_read_32((TSI_CLK_BASE+0x04)) | 0x5000));

                /* Init KeyStore */
                /* KS INIT(KS_CTL[8]) + START(KS_CTL[0]) */
		mmio_write_32((KS_BASE+0x00), 0x101);
		while ((mmio_read_32((KS_BASE+0x08)) & 0x80) == 0)
                        ;   /* wait for INITDONE(KS_STS[7]) set */
		while (mmio_read_32((KS_BASE+0x08)) & 0x4)
                        ;      /* wait for BUSY(KS_STS[2]) cleared */

		/* enable SHA, AES, and ECC */
		/* SHA mode 256, in/out swap, key len 0 */
		SHA_Open(SHA_MODE_SHA256, SHA_IN_OUT_SWAP, 0);

		/* calculate SHA-256 HASH */
		SHA_SetDMATransfer(base, size-sizeof(IMAGE_INFO_T));
		/* Clear stale SHA completion/error flags before starting DMA. */
		mmio_write_32(INTSTS, INTSTS_HMACIF | INTSTS_HMACEIF);
		SHA_Start(CRYPTO_DMA_ONE_SHOT);

		/* Wait for a terminal event and for the SHA engine/DMA to become idle. */
		do {
			status = mmio_read_32(INTSTS) & (INTSTS_HMACIF | INTSTS_HMACEIF);
		} while (status == 0U);

		while ((mmio_read_32(HMAC_STS) & (HMAC_STS_BUSY | HMAC_STS_DMABUSY)) != 0U)
			;

		status |= mmio_read_32(INTSTS) & (INTSTS_HMACIF | INTSTS_HMACEIF);
		mmio_write_32(INTSTS, status);
		if ((status & INTSTS_HMACEIF) != 0U) {
			ERROR("SHA operation failed\n");
			return 1;
		}

		SHA_Read(shaDigest);
		for (j=7, k=0; j>=0; j--, k++)
			tmpbuf[j] = Swap32(shaDigest[k]);
		Reg2Hex(64, tmpbuf, param);

		ptr = (unsigned int *)image_info->signatureR;
		for (j=7, k=0; j>=0; j--, k++)
			tmpbuf[j] = Swap32(*(ptr+k));
		Reg2Hex(64, tmpbuf, (param+128));

		ptr = (unsigned int *)image_info->signatureS;
		for (j=7, k=0; j>=0; j--, k++)
			tmpbuf[j] = Swap32(*(ptr+k));
		Reg2Hex(64, tmpbuf, (param+256));

		inv_dcache_range(base, size);
		if (ECC_VerifySignature_KS(param, 0x86, 0x87, (param+128), (param+256)) < 0)
			return 1;
	}

	return 0;
}

int ma35d1_fip_deaes(uintptr_t base, size_t size) {
	int sid, j;
	volatile unsigned char *param = (volatile unsigned char *)TSI_PARAM_BASE;
	unsigned int volatile u32SysCfg;
	uint32_t status;

	if (size <= sizeof(IMAGE_INFO_T))
		return 1;

	u32SysCfg = mmio_read_32(SYS_CHIPCFG);
	if ((u32SysCfg & 0x100) == 0x000)       /* 0: TSI; 1: crypto */
	{

		/* AES decrypt */
		if (TSI_Open_Session(C_CODE_AES, &sid) != 0)
			return 1;
		inv_dcache_range(TSI_PARAM_BASE, 32);
		for (j=0; j<32; j++)
			*(param+j) = 0;
		flush_dcache_range(TSI_PARAM_BASE, 32);
		if (TSI_AES_Set_IV(sid, (unsigned int)TSI_PARAM_BASE) != 0)
			return 1;
		if (TSI_AES_Set_Mode(sid, 0, 0, 1, 1, 0, 0, 2, AES_KEY_SIZE_256, 5, 8) != 0)
			return 1;
		if (TSI_AES_Run(sid, 1, size-sizeof(IMAGE_INFO_T), base, base) != 0)
			return 1;
		TSI_Close_Session(C_CODE_AES, sid);
		inv_dcache_range(base, size);
		TSI_Reset();
	} else { /* crypto */

		/* AES, channel 0, AES decode, CFB mode, key 256, in/out swap */
		mmio_write_32(AES_IV(0), 0);
		mmio_write_32(AES_IV(1), 0);
		mmio_write_32(AES_IV(2), 0);
		mmio_write_32(AES_IV(3), 0);

		/* AES decrypt */
		mmio_write_32(AES_SADDR, base);
		mmio_write_32(AES_DADDR, base);
		mmio_write_32(AES_CNT, size - sizeof(IMAGE_INFO_T));

		/* 0x2<<KSCTL_RSSRC_Pos | KSCTL_RSRC_Msk | 8 */
		mmio_write_32(AES_KSCTL,  (0x2<<6) | (0x1<<5) | 8); /* from KS_OTP */

		/* Clear stale AES completion/error flags before starting DMA. */
		mmio_write_32(INTSTS, INTSTS_AESIF | INTSTS_AESEIF);

		/* ((AES_MODE_CFB << CRPT_AES_CTL_OPMODE_Pos) |
		   (AES_KEY_SIZE_256 << CRPT_AES_CTL_KEYSZ_Pos)) |
		   CRPT_AES_CTL_INSWAP_Msk | CRPT_AES_CTL_OUTSWAP_Msk |
		   CRPT_AES_CTL_DMAEN_Msk | CRPT_AES_CTL_DMALAST_Msk | CRPT_AES_CTL_START_Msk  */
		mmio_write_32(AES_CTL, ((2<<8) | (2<<2)) | (1<<23) | (1<<22) |
				(1<<7) | (1<<5) | (1<<0));
		/* Wait for AES completion or error and for the engine to become idle. */
		do {
			status = mmio_read_32(INTSTS) & (INTSTS_AESIF | INTSTS_AESEIF);
		} while (status == 0U);

		while ((mmio_read_32(AES_STS) & AES_STS_BUSY) != 0U)
			;

		status |= mmio_read_32(INTSTS) & (INTSTS_AESIF | INTSTS_AESEIF);
		mmio_write_32(INTSTS, status);
		inv_dcache_range(base, size);

		if ((status & INTSTS_AESEIF) != 0U)
			return 1;
	}

	return 0;
}
#endif

/*
 * bl2_platform_setup()
 * MMU on - enabled by bl2_plat_arch_setup()
 */
void bl2_platform_setup(void)
{
	unsigned long size;

	/* Compare the controller's DDR window with the configuration. */
	size = (mmio_read_32(UMCTL2_BA + 0xf08) + 1) * 0x10000000;
	if (size != MA35D1_DDR_MAX_SIZE)
		WARN("Wrong DDR size [0x%lx/0x%x]\n", size,
		     MA35D1_DDR_MAX_SIZE);

	ma35d1_security_setup();
}


void bl2_plat_arch_setup(void)
{
	/* Setup the MMU here */
	mmap_add_region(BL_CODE_BASE, BL_CODE_BASE,
			BL_CODE_END - BL_CODE_BASE,
			MT_CODE | MT_SECURE);

	/* Prevent corruption of preloaded Device Tree */
	mmap_add_region(DTB_BASE, DTB_BASE,
			DTB_LIMIT - DTB_BASE,
			MT_RO_DATA | MT_SECURE);

	/* config MMC */
	configure_mmu();

	generic_delay_timer_init();

	/* TODO: system config initial, power? */

	ma35d1_arch_security_setup();

	ma35d1_io_setup();
}

/* Load SCP_BL2 for the M4 or A35 while holding M4 reset. */
int plat_ma35d1_bl2_handle_scp_bl2(image_info_t *scp_bl2_image_info)
{
	if (scp_bl2_image_info->image_size > 0x80000) {	/* 512KB */
		WARN("SCP image exceeds 512 KiB\n");
		return -1;
	}

	/* unlock */
	mmio_write_32(SYS_RLKTZS, 0x59);
	mmio_write_32(SYS_RLKTZS, 0x16);
	mmio_write_32(SYS_RLKTZS, 0x88);

	/* Stop MCU - Enable M4 Core reset */
	mmio_write_32(SYS_IPRST0, mmio_read_32(SYS_IPRST0) | 0x8);

	/* Load the SCP image for the selected core. */
	INFO("Load SCP_BL2\n");
	if (SCPBL2_BASE == 0x24000000) {
		if (scp_bl2_image_info->image_size <= 0x20000) {	/* 128KB */
			memcpy((void *)0x24000000,
			       (const void *)scp_bl2_image_info->image_base,
			       scp_bl2_image_info->image_size);

			flush_dcache_range(0x24000000,
					   scp_bl2_image_info->image_size);
		} else {
			memcpy((void *)0x24000000,
			       (const void *)scp_bl2_image_info->image_base, 0x20000);
			memcpy((void *)0x80020000,
			       (const uint8_t *)scp_bl2_image_info->image_base + 0x20000,
			       scp_bl2_image_info->image_size - 0x20000);

			flush_dcache_range(0x24000000, 0x20000);
			flush_dcache_range(0x80020000,
					   scp_bl2_image_info->image_size - 0x20000);
		}
	} else {
		memcpy((void *)SCPBL2_BASE,
		       (const void *)scp_bl2_image_info->image_base,
		       scp_bl2_image_info->image_size);
		flush_dcache_range(SCPBL2_BASE, scp_bl2_image_info->image_size);
		mmio_write_32(SYS_BA + 0x48, SCPBL2_BASE);
	}

	/* Enable RTP clock */
	mmio_write_32(CLK_SYSCLK0, mmio_read_32(CLK_SYSCLK0) | 0x2);

	/* lock */
	mmio_write_32(SYS_RLKTZS, 0);

	return 0;
}

static uint32_t ma35d1_get_spsr_for_bl32_entry(void)
{
	return 0;
}

static uint32_t ma35d1_get_spsr_for_bl33_entry(void)
{
	unsigned int mode;
	uint32_t spsr;

	/* Figure out what mode we enter the non-secure world in */
	mode = (el_implemented(2) != EL_IMPL_NONE) ? MODE_EL2 : MODE_EL1;

	/*
	 * TODO: Consider the possibility of specifying the SPSR in
	 * the FIP ToC and allowing the platform to have a say as
	 * well.
	 */
	spsr = SPSR_64(mode, MODE_SP_ELX, DISABLE_ALL_EXCEPTIONS);
	return spsr;
}

/*******************************************************************************
 * This function can be used by the platforms to update/use image
 * information for given `image_id`.
 ******************************************************************************/
int bl2_plat_handle_post_image_load(unsigned int image_id)
{
	int err = 0;
	bl_mem_params_node_t *bl_mem_params = get_bl_mem_params_node(image_id);

	bl_mem_params_node_t *pager_mem_params;
	bl_mem_params_node_t *paged_mem_params = NULL;

	assert(bl_mem_params != NULL);

#if FIP_DE_AES
	/* Skip crypto only for an intentionally unloaded, empty image. */
	if (((bl_mem_params->image_info.h.attr & IMAGE_ATTRIB_SKIP_LOADING) == 0U) ||
	    (bl_mem_params->image_info.image_size != 0U)) {
		if (ma35d1_fip_verify(bl_mem_params->image_info.image_base,
					    bl_mem_params->image_info.image_size) != 0) {
			ERROR("ECC authenticate fail.\n");
#if MA35_ANTI_ROLLBACK_AB_BOOT
			return -1;
#else
			while (1)
				;
#endif
		}
		if (ma35d1_fip_deaes(bl_mem_params->image_info.image_base,
					   bl_mem_params->image_info.image_size) != 0) {
			ERROR("FIP decryption failed.\n");
			/* A failed TSI command may still have DMA in progress. */
			if ((mmio_read_32(SYS_CHIPCFG) & 0x100) == 0U)
				panic();
			return -1;
		}
	}
#endif

	switch (image_id) {
	case BL32_IMAGE_ID:
		pager_mem_params = get_bl_mem_params_node(BL32_EXTRA1_IMAGE_ID);
		assert(pager_mem_params);

		paged_mem_params = get_bl_mem_params_node(BL32_EXTRA2_IMAGE_ID);
		assert(paged_mem_params);

		err = parse_optee_header(&bl_mem_params->ep_info,
				&pager_mem_params->image_info,
				&paged_mem_params->image_info);
		if (err != 0) {
			WARN("OPTEE header parse error.\n");
		}

		/*
		 * Keep the architecture and pageable image arguments from the
		 * OP-TEE header for the upstream OPTEED handoff protocol.
		 */
		bl_mem_params->ep_info.args.arg3 = 0;

		bl_mem_params->ep_info.spsr = ma35d1_get_spsr_for_bl32_entry();

		break;

	case BL33_IMAGE_ID:
		/* BL33 expects to receive the primary CPU MPID (through r0) */
		bl_mem_params->ep_info.args.arg0 = 0xffff & read_mpidr();
		bl_mem_params->ep_info.args.arg1 = 0U;
#if OTP_ANTI_ROLLBACK
		if (mmio_read_32(MA35D1_VERSION_INFO_BASE +
				 MA35D1_VERSION_INFO_MAGIC_OFFSET) !=
		    MA35D1_VERSION_INFO_MAGIC)
			return -1;
		dsbsy();
		bl_mem_params->ep_info.args.arg1 =
			mmio_read_32(MA35D1_VERSION_INFO_BASE +
				     MA35D1_VERSION_INFO_LINUX_OTP_OFFSET);
#endif
		bl_mem_params->ep_info.spsr = ma35d1_get_spsr_for_bl33_entry();
		break;

	case SCP_BL2_IMAGE_ID:
		/* Keep only an M4 surviving a WDT1-only reset of A35. */
		if ((SCPBL2_BASE == U(0x24000000)) &&
		    ((mmio_read_32(SYS_RSTSTS) & U(0x00ffffff)) ==
		     BIT_32(10)) &&
		    ((mmio_read_32(SYS_IPRST0) & BIT_32(3)) == 0U)) {
			INFO("Keep the running M4 image\n");
		} else {
			err = plat_ma35d1_bl2_handle_scp_bl2(
				&bl_mem_params->image_info);
			if (err != 0) {
				WARN("Failure in platform-specific handling of SCP_BL2 image.\n");
			}
		}
		/* Acknowledge observed flags, including our own M4 reset. */
		mmio_write_32(SYS_RSTSTS,
			      mmio_read_32(SYS_RSTSTS) & U(0x00ffffff));
		break;

	default:
		/* Do nothing in default case */
		break;
	}

	return err;
}
