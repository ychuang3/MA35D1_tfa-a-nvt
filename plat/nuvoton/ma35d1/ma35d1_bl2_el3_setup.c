/*
 * Copyright (C) 2020 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <endian.h>
#include <errno.h>

#include <arch_helpers.h>
#include <common/debug.h>
#include <drivers/delay_timer.h>
#include <drivers/generic_delay_timer.h>
#include <drivers/nuvoton/uart_ma35d1.h>
#include <lib/mmio.h>
#include <plat/arm/common/plat_arm.h>
#include <platform_def.h>
#include <ma35d1_otp_fuse.h>
#include <ma35d1_version_info.h>
#include <tsi_cmd.h>

#include "ma35d1_private.h"


#if OTP_ANTI_ROLLBACK
/* Increase the count for releases that require a higher OTP version floor. */
#define MA35D1_BL2_FW_VERSION_COUNT	MA35_BL2_VERSION
#if (MA35D1_BL2_FW_VERSION_COUNT < 0) || \
    (MA35D1_BL2_FW_VERSION_COUNT > OTP_BL2_CTR_MAX_VALUE)
#error "BL2 firmware counter exceeds OTP capacity"
#endif

__aligned(64) static unsigned char tsi_patch_image[] = {
	0xe9, 0xc3, 0x66, 0xe4, 0x2a, 0xea, 0x40, 0x88, 0x77, 0xa7, 0x66, 0xd7, 0x59, 0x56, 0x94, 0x23,
	0x72, 0xd7, 0x4f, 0xff, 0x8b, 0x5f, 0x97, 0x75, 0x5d, 0xc9, 0x73, 0x6c, 0x8e, 0xba, 0xec, 0x90,
	0x38, 0xf9, 0xf2, 0x2e, 0x76, 0x17, 0xcb, 0xbe, 0x29, 0xf2, 0x15, 0x7d, 0x49, 0x43, 0x36, 0xc6,
	0x4b, 0xd7, 0x15, 0x6d, 0x5b, 0xe5, 0x14, 0x5e, 0x0e, 0x4b, 0x27, 0x5d, 0xbf, 0x31, 0x63, 0x4b,
	0x17, 0xae, 0x34, 0xba, 0xb9, 0x11, 0xb0, 0xd8, 0x20, 0xa8, 0xea, 0x5d, 0x3a, 0xd9, 0x76, 0xa8,
	0xce, 0x70, 0xba, 0x0a, 0xc3, 0x9d, 0xfe, 0x78, 0xea, 0x8c, 0xb1, 0x00, 0x35, 0x3a, 0x4f, 0x31,
	0x76, 0x57, 0x0c, 0x47, 0x2a, 0x49, 0x64, 0x71, 0x29, 0x45, 0x4f, 0x87, 0x38, 0xc4, 0x43, 0xfa,
	0xb9, 0x36, 0x4a, 0x7d, 0xd2, 0xf4, 0xbc, 0xf5, 0x8e, 0x52, 0xa0, 0xf6, 0x65, 0xb7, 0x43, 0xd1,
	0xf5, 0x56, 0x69, 0x75, 0x70, 0x95, 0xba, 0x5e, 0xaa, 0x54, 0x21, 0xc7, 0x5c, 0xe9, 0x68, 0x4a,
	0x6c, 0x4f, 0x15, 0x01, 0xa2, 0x56, 0xde, 0x0b, 0xa6, 0xe1, 0x3f, 0x4a, 0xc6, 0x43, 0xfa, 0x77,
	0x58, 0xc7, 0xde, 0xc5, 0x45, 0x33, 0xe7, 0xc8, 0x32, 0x15, 0x1c, 0xe9, 0x3b, 0xcf, 0x5f, 0x0c,
	0x53, 0x59, 0x4d, 0x9d, 0x90, 0x7e, 0x90, 0xc6, 0xbd, 0x2b, 0x0f, 0xf7, 0xb4, 0x38, 0x14, 0x64,
	0x7c, 0x7d, 0x22, 0x3e, 0x37, 0x75, 0x6c, 0x8e, 0xdf, 0x9e, 0x98, 0xb3, 0xf5, 0xd5, 0xc2, 0xca,
	0x58, 0x40, 0xb3, 0x79, 0xdc, 0xb1, 0xcc, 0x1f, 0xff, 0xe8, 0xbf, 0x45, 0x39, 0xd5, 0x8d, 0x2d,
	0xd8, 0xdd, 0x41, 0xce, 0x9a, 0x48, 0x78, 0x42, 0xb6, 0x04, 0x9a, 0x9c, 0x81, 0x8a, 0xf4, 0xde,
	0xdd, 0xe2, 0xec, 0x5a, 0x2a, 0x26, 0x6b, 0x5b, 0xe5, 0xa4, 0xae, 0x50, 0x0f, 0x56, 0x14, 0x28,
	0x37, 0x7d, 0x43, 0x6b, 0x23, 0x3b, 0x41, 0x50, 0xb1, 0x43, 0xc6, 0xc5, 0x75, 0xbd, 0x06, 0xfa,
	0xd6, 0x2a, 0x79, 0x8d, 0x3e, 0x2e, 0x80, 0xad, 0x6e, 0xd3, 0x84, 0x47, 0x0f, 0x9d, 0xdb, 0x0e,
	0xf8, 0xc7, 0xc8, 0x91, 0xa2, 0xe6, 0x94, 0x12, 0x02, 0x4e, 0x2c, 0x45, 0xc1, 0xdc, 0xe4, 0x05,
	0x79, 0x15, 0x43, 0x79, 0x7e, 0x28, 0x89, 0xf9, 0x9f, 0xcc, 0x16, 0x74, 0xda, 0x86, 0x22, 0xfb,
	0x68, 0x02, 0xa3, 0xba, 0x2f, 0xd7, 0xa5, 0xa0, 0x90, 0x46, 0x3c, 0x63, 0x40, 0xb0, 0xf1, 0xb8,
	0x1b, 0x62, 0x29, 0x18, 0x07, 0x1a, 0xa5, 0x4d, 0x73, 0xba, 0xa5, 0x4d, 0x2b, 0x04, 0x47, 0x31,
	0x14, 0x49, 0x81, 0x7e, 0x1b, 0xed, 0x77, 0x4f, 0xc6, 0xc5, 0x47, 0xb6, 0x2d, 0xa9, 0x24, 0x44,
	0xb2, 0xbf, 0x3a, 0x1b, 0xfa, 0x58, 0x5b, 0xb4, 0xb7, 0xca, 0xd5, 0xb1, 0x26, 0x03, 0x1d, 0x6e,
	0x18, 0x7a, 0x32, 0x95, 0x68, 0xde, 0x69, 0x5d, 0xa6, 0x3c, 0x50, 0x6f, 0x33, 0xc2, 0x5c, 0x9f,
	0xcd, 0xa4, 0xbc, 0x85, 0xc9, 0x34, 0x24, 0xa2, 0x15, 0x4d, 0x8f, 0xd7, 0x89, 0xe5, 0x11, 0x8e,
	0x70, 0x3f, 0x25, 0x16, 0x41, 0x50, 0xa7, 0x01, 0x75, 0x01, 0xd2, 0x33, 0x91, 0x92, 0xdd, 0x0c,
	0x74, 0x1b, 0x2b, 0xb4, 0x1d, 0xc9, 0x06, 0x82, 0x5d, 0xbc, 0x21, 0xc6, 0x9a, 0x93, 0xbf, 0x63,
	0xb8, 0x54, 0xee, 0xd7, 0xcd, 0x48, 0x97, 0x9a, 0x14, 0x48, 0x15, 0x9d, 0x72, 0x9e, 0x08, 0x77,
	0x89, 0xe1, 0x41, 0x51, 0x22, 0x65, 0xb8, 0x10, 0x21, 0x1d, 0x90, 0x57, 0x9e, 0x1b, 0xbc, 0xb5,
	0xd9, 0x4f, 0x83, 0x32, 0x73, 0x84, 0x75, 0xac, 0xe9, 0xd7, 0xf8, 0xa1, 0x6c, 0x80, 0x21, 0xa6,
	0xcf, 0x65, 0xea, 0x85, 0x9c, 0x59, 0x22, 0x2e, 0x35, 0x6e, 0xef, 0x9b, 0x43, 0x32, 0x97, 0x9c,
	0xd7, 0x4d, 0xc5, 0xac, 0x4f, 0xc5, 0x74, 0x02, 0x71, 0xa8, 0xc5, 0x68, 0x78, 0xf1, 0xe2, 0xc6,
	0x86, 0x6c, 0xb0, 0x10, 0x6d, 0x6b, 0xb2, 0x83, 0xd0, 0xea, 0x32, 0xd5, 0xdd, 0xc1, 0xeb, 0xdf,
	0xb9, 0x8d, 0xf7, 0xfe, 0x9b, 0xec, 0xce, 0x75, 0xf5, 0xc7, 0x32, 0x86, 0x1c, 0xf0, 0xae, 0x87,
	0x0f, 0x65, 0xea, 0xed, 0x05, 0x22, 0x63, 0x7b, 0x3a, 0x7e, 0x05, 0xa7, 0x4e, 0xc5, 0x91, 0x15,
	0xb1, 0xbf, 0x3b, 0x04, 0xd3, 0x94, 0xb7, 0x3c, 0x7b, 0xc8, 0xf1, 0xc7, 0x89, 0xd5, 0x76, 0xba,
	0xa6, 0x68, 0x46, 0xdd, 0xec, 0x70, 0xed, 0xc7, 0xfd, 0x1f, 0xaa, 0x65, 0xa9, 0xd4, 0xbe, 0xd0,
	0xb7, 0x4c, 0x7e, 0x98, 0xb4, 0x1a, 0xb9, 0xaa, 0x4d, 0x1e, 0x95, 0x32, 0xfc, 0xa8, 0x8b, 0xc0,
	0xda, 0x87, 0x42, 0x07, 0x73, 0xb8, 0xf9, 0x79, 0x61, 0x79, 0x59, 0x3e, 0x5b, 0xc7, 0x4a, 0x50,
	0xd4, 0xb0, 0xae, 0x77, 0xe1, 0xc7, 0xab, 0x19, 0xac, 0x3d, 0x69, 0xb6, 0x66, 0x23, 0x75, 0x37,
	0x07, 0x67, 0xf7, 0x81, 0xeb, 0x9f, 0x13, 0xcd, 0x7e, 0xc0, 0xd1, 0x46, 0xc3, 0xda, 0x6f, 0x09,
	0x78, 0x72, 0x30, 0x5d, 0x7e, 0x26, 0x24, 0xe4, 0xb7, 0x68, 0xb9, 0x77, 0x44, 0xa9, 0x64, 0xd1,
	0xfe, 0x75, 0x43, 0xf1, 0xc6, 0x25, 0x9b, 0xd7, 0xfb, 0x3c, 0xba, 0x17, 0x82, 0x72, 0x8a, 0x73,
	0x5c, 0x19, 0x17, 0xea, 0xa1, 0x45, 0xfe, 0x42, 0x90, 0x3f, 0xa1, 0xf0, 0xe5, 0xf5, 0xbe, 0xe3,
	0x27, 0xd0, 0x45, 0x00, 0x61, 0x61, 0x7e, 0x4b, 0xa9, 0x9b, 0xfe, 0x63, 0x3e, 0xc6, 0xed, 0x52,
	0xae, 0x2a, 0xd5, 0x94, 0xe1, 0xa1, 0x3a, 0xcf, 0x99, 0x33, 0x26, 0x1d, 0xb7, 0xe5, 0x66, 0x32,
	0xbf, 0x36, 0x74, 0x2e, 0xf8, 0x55, 0xd2, 0x22, 0x36, 0x6e, 0xce, 0x47, 0x88, 0x81, 0x9c, 0xf5,
	0xf8, 0x55, 0x01, 0x85, 0xad, 0x60, 0x8e, 0x7b, 0x6e, 0xc8, 0x0f, 0xf9, 0xf8, 0xe6, 0x08, 0x33,
	0x61, 0x74, 0x44, 0xed, 0xbd, 0xc6, 0xba, 0xef, 0x45, 0xc6, 0xa7, 0x0d, 0xa7, 0xa8, 0x96, 0x69,
	0xe8, 0x3e, 0x2b, 0x7a, 0x4b, 0xc5, 0x1f, 0x0f, 0xc7, 0x77, 0xb7, 0x3e, 0x12, 0x1c, 0xa6, 0x7b,
	0xd1, 0xdb, 0x35, 0x69, 0x37, 0x6e, 0x2c, 0xcb, 0xc1, 0x11, 0x9a, 0x5a, 0xe7, 0x5c, 0x64, 0x7b,
	0x0b, 0x42, 0xf2, 0x3f, 0x18, 0x76, 0x92, 0x34, 0x58, 0x60, 0xa0, 0xdb, 0xad, 0x9f, 0x1d, 0x04,
	0xbc, 0x47, 0xc1, 0x99, 0x2c, 0xc1, 0x5f, 0x4d, 0xf2, 0x02, 0xd9, 0x97, 0xcb, 0x36, 0x57, 0x73,
	0x2a, 0x7a, 0x63, 0xb2, 0xb5, 0xdf, 0x33, 0x76, 0x33, 0x0a, 0xd8, 0x55, 0x3c, 0xa3, 0x8c, 0x67,
	0xaa, 0xe8, 0x35, 0x85, 0x4c, 0xa5, 0xd0, 0x06, 0x40, 0x41, 0x1e, 0x42, 0x59, 0x7a, 0xa6, 0x2e,
};

static int ma35d1_tsi_init(void)
{
	uint32_t version_code;
	unsigned int attempt;
	int ret;

	if ((mmio_read_32(SYS_CHIPCFG) & U(0x100)) != 0U)
		return -ENOTSUP;
	/* Early BL2 has no cache maintenance/mapping contract for TSI DMA. */
	if ((read_sctlr_el3() & SCTLR_C_BIT) != 0U)
		return -EPERM;
	generic_delay_timer_init();
	/* WHC1 is the transport used by tsi_send_command()/tsi_wait_ack(). */
	mmio_setbits_32(CLK_SYSCLK1, U(0x20));
	ret = TSI_Reset();
	if (ret != ST_SUCCESS)
		return ret;
	ret = TSI_Get_Version(&version_code);
	for (attempt = 0; ret == ST_WAIT_TSI_SYNC && attempt < 3U; attempt++) {
		ret = TSI_Sync();
		if (ret != ST_SUCCESS)
			return ret;
		ret = TSI_Get_Version(&version_code);
	}
	if (ret != ST_SUCCESS)
		return ret;
	INFO("TSI F/W version: %x\n", version_code);
	/* Match the source's aligned, pre-DDR, 32-bit-address patch transfer. */
	dsbsy();
	ret = TSI_Load_Image((uint32_t)(uintptr_t)tsi_patch_image,
			     sizeof(tsi_patch_image));
	dsbsy();
	return ret;
}

static void ma35d1_bl2_check_rollback(void)
{
	uint32_t otp_ctr, fip_otp_ctr, linux_otp_ctr;
	uint32_t offset;
	int ret;

	/* Version publication and the TSI DMA path require the early cache state. */
	if ((read_sctlr_el3() & SCTLR_C_BIT) != 0U) {
		ERROR("BL2: OTP check requires the early cache state\n");
		panic();
	}
	if ((mmio_read_32(SYS_CHIPCFG) & U(0x100)) == 0U) {
		ret = ma35d1_tsi_init();
		if (ret != 0) {
			ERROR("BL2: TSI OTP patch initialization failed (%d)\n", ret);
			panic();
		}
	}
	printf("BL2 firmware version: count=%u\n", MA35D1_BL2_FW_VERSION_COUNT);
	if ((ma35d1_otp_fuse_ctr_read(&otp_ctr) != 0) ||
	    (ma35d1_otp_fip_ctr_read(&fip_otp_ctr) != 0) ||
	    (ma35d1_otp_kernel_ctr_read(&linux_otp_ctr) != 0)) {
		ERROR("Version info: unable to verify OTP counters\n");
		panic();
	}
	if (MA35D1_BL2_FW_VERSION_COUNT < otp_ctr) {
		ERROR("BL2 firmware version rollback detected!\n");
		panic();
	}
	/* A lower image count was rejected above; only a higher count remains. */
	if (MA35D1_BL2_FW_VERSION_COUNT != otp_ctr) {
		ret = ma35d1_otp_fuse_ctr_set(MA35D1_BL2_FW_VERSION_COUNT);
		if (ret != 0) {
			ERROR("BL2: unable to raise OTP counter (%d)\n", ret);
			panic();
		}
		otp_ctr = MA35D1_BL2_FW_VERSION_COUNT;
		printf("OTP fuse counter updated to %u\n",
		       MA35D1_BL2_FW_VERSION_COUNT);
	}
	printf("OTP counter => BL2: %u, FIP: %u, Linux: %u\n",
	       otp_ctr, fip_otp_ctr, linux_otp_ctr);

	/* FIP image count is not published yet; initialize its reserved slots. */
	for (offset = MA35D1_VERSION_INFO_FIP_IMAGE_OFFSET;
	     offset <= MA35D1_VERSION_INFO_RESERVED4_OFFSET; offset += U(4))
		mmio_write_32(MA35D1_VERSION_INFO_BASE + offset, 0U);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_BL2_IMAGE_OFFSET,
		      MA35D1_BL2_FW_VERSION_COUNT);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_BL2_OTP_OFFSET, otp_ctr);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_FIP_OTP_OFFSET, fip_otp_ctr);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_LINUX_OTP_OFFSET, linux_otp_ctr);
	/* Complete the record before making its validity marker visible. */
	dsbsy();
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_MAGIC_OFFSET,
		      MA35D1_VERSION_INFO_MAGIC);
	dsbsy();
}
#endif

#if MA35D1_ENABLE_RMA
#define RMA_UART_BASE		U(0x40700000)
#define RMA_VERSION_REG		(SYS_BA + U(0x1f0))
#define RMA_PLM_STAGE		(SSPCC_BASE + U(0x704))
#define RMA_GPE_PUSEL		U(0x40040130)
#define RMA_DEPLOYED_PASSWORD	(SYS_BA + U(0x1b0))
#define RMA_PASSWORD_DIGITS	8U
#define RMA_HEX_DIGITS		64U
#define RMA_WORDS		8U
#define RMA_ENTRY_US		200000U
#define RMA_ESCAPE_US		5000000U
#define RMA_INPUT_US		30000000U
#define RMA_FIFO_US		10000U

#if FIP_DE_AES
static uint32_t rma_plain[RMA_WORDS] __aligned(CACHE_WRITEBACK_GRANULE);
static uint32_t rma_cipher[RMA_WORDS] __aligned(CACHE_WRITEBACK_GRANULE);
#endif

static bool rma_supported(void)
{
	/* Keep the source B-version, Deployed and TSI-only predicates. */
	return ((mmio_read_32(RMA_VERSION_REG) & U(0x0f000000)) ==
		U(0x01000000)) &&
	       ((mmio_read_32(RMA_PLM_STAGE) & U(0xf)) == U(0x3)) &&
	       ((mmio_read_32(SYS_CHIPCFG) & U(0x100)) == 0U);
}

static int rma_reset_rx(void)
{
	uint64_t deadline = timeout_init_us(RMA_FIFO_US);

	mmio_setbits_32(RMA_UART_BASE + UARTFCR, UARTFCR_RXCLR);
	while ((mmio_read_32(RMA_UART_BASE + UARTFCR) & UARTFCR_RXCLR) != 0U) {
		if (timeout_elapsed(deadline))
			return -ETIMEDOUT;
	}
	return 0;
}

static int rma_getc(uint64_t deadline, unsigned int *ch)
{
	uint32_t status;

	while (!timeout_elapsed(deadline)) {
		status = mmio_read_32(RMA_UART_BASE + UARTFSR);
		if ((status & (UARTFSR_BRK | UARTFSR_FERR | UARTFSR_PERR |
			       UARTFSR_OVRF)) != 0U)
			return -EIO;
		if ((status & UARTFSR_RXFIFOEMT) == 0U) {
			*ch = mmio_read_32(RMA_UART_BASE + UARTRX) & U(0xff);
			return 0;
		}
	}
	return -ETIMEDOUT;
}

static int rma_puts(const char *text)
{
	uint64_t deadline = timeout_init_us(RMA_ESCAPE_US);

	while (*text != '\0') {
		while ((mmio_read_32(RMA_UART_BASE + UARTFSR) &
			UARTFSR_TXFIFOFULL) != 0U) {
			if (timeout_elapsed(deadline))
				return -ETIMEDOUT;
		}
		mmio_write_32(RMA_UART_BASE + UARTTX, (unsigned char)*text++);
	}
	return 0;
}

static int rma_read_hex(uint32_t *words, unsigned int digits)
{
	uint64_t deadline = timeout_init_us(RMA_INPUT_US);
	unsigned int ch, count = 0U, digit;
	int ret;

	if ((digits != RMA_HEX_DIGITS) && (digits != RMA_PASSWORD_DIGITS))
		return -EINVAL;
	for (unsigned int i = 0U; i < digits / 8U; i++)
		words[i] = 0U;
	for (;;) {
		ret = rma_getc(deadline, &ch);
		if (ret != 0)
			return ret;
		if ((ch == '\n') && (count == 0U))
			continue;
		if (ch == '\r')
			return (count == digits) ? 0 : -EINVAL;
		if (count >= digits)
			return -E2BIG;
		if ((ch >= '0') && (ch <= '9'))
			digit = ch - '0';
		else if ((ch >= 'a') && (ch <= 'f'))
			digit = ch - 'a' + 10U;
		else if ((ch >= 'A') && (ch <= 'F'))
			digit = ch - 'A' + 10U;
		else
			return -EINVAL;
		words[count / 8U] = (words[count / 8U] << 4) | digit;
		count++;
	}
}

#if FIP_DE_AES
static void rma_clear_buffers(bool output_used)
{
	volatile uint32_t *plain = rma_plain;
	volatile uint32_t *cipher = rma_cipher;
	volatile uint32_t *output = (volatile uint32_t *)TSI_PARAM_BASE;

	for (unsigned int i = 0U; i < RMA_WORDS; i++) {
		plain[i] = 0U;
		cipher[i] = 0U;
		if (output_used)
			output[i] = 0U;
	}
	dsbsy();
}
#endif

static int rma_sync_tsi(void)
{
	int ret = ST_CMD_ACK_TIME_OUT;

	mmio_setbits_32(CLK_SYSCLK1, U(0x10));
	for (unsigned int i = 0U; i < 3U; i++) {
		ret = TSI_Sync();
		if (ret == 0)
			return 0;
	}
	return ret;
}

static int enter_rma_state(void)
{
#if FIP_DE_AES
	volatile uint32_t *output = (volatile uint32_t *)TSI_PARAM_BASE;
	bool output_used = false;
	uint32_t diff = 0U;
	int close_ret, sid;
#else
	uint32_t password = 0U;
#endif
	uint64_t deadline;
	unsigned int ch;
	int ret;

	ret = rma_puts("please press the 'Esc' first\r\n");
	if (ret != 0)
		goto out;
	ret = rma_reset_rx();
	if (ret != 0)
		goto out;
	deadline = timeout_init_us(RMA_ESCAPE_US);
	do {
		ret = rma_getc(deadline, &ch);
		if (ret != 0)
			goto out;
	} while (ch != U(0x1b));

#if FIP_DE_AES
	ret = rma_puts("please input 64 char raw data\r\n");
	if (ret != 0)
		goto out;
	ret = rma_read_hex(rma_plain, RMA_HEX_DIGITS);
	if (ret != 0)
		goto out;
	ret = rma_puts("done\r\nplease input 64 char encrypt data\r\n");
	if (ret != 0)
		goto out;
	ret = rma_read_hex(rma_cipher, RMA_HEX_DIGITS);
	if (ret != 0)
		goto out;

	ret = rma_sync_tsi();
	if (ret != 0)
		goto out;
	ret = TSI_Open_Session(C_CODE_AES, &sid);
	if (ret != 0)
		goto out;
	output_used = true;
	for (unsigned int i = 0U; i < RMA_WORDS; i++)
		output[i] = 0U;
	dsbsy();
	ret = TSI_AES_Set_IV(sid, TSI_PARAM_BASE);
	if (ret != 0)
		goto close_session;
	/* Preserve the source AES-256 CBC / OTP key slot 8 parameters. */
	ret = TSI_AES_Set_Mode(sid, 0, 0, 1, 1, 0, 0, 2, 2,
			       SEL_KEY_FROM_KS_OTP, 8);
	if (ret != 0)
		goto close_session;
	ret = TSI_AES_Run(sid, 1, 32, (uint32_t)(uintptr_t)rma_cipher,
			  TSI_PARAM_BASE);
close_session:
	close_ret = TSI_Close_Session(C_CODE_AES, sid);
	if (ret == 0)
		ret = close_ret;
	if (ret != 0) {
		/* Do not reuse a crypto session whose completion is uncertain. */
		if (TSI_Reset() != 0)
			panic();
		goto out;
	}
	dsbsy();
	for (unsigned int i = 0U; i < RMA_WORDS; i++)
		diff |= output[i] ^ rma_plain[i];
	if (diff != 0U) {
		ret = -EPERM;
		goto out;
	}

	rma_clear_buffers(output_used);
#else
	ret = rma_puts("please input the deployed password\r\n");
	if (ret != 0)
		goto out;
	ret = rma_read_hex(&password, RMA_PASSWORD_DIGITS);
	if (ret != 0)
		goto out;
	ret = rma_sync_tsi();
	if (ret != 0)
		goto out;
	/* Match the source eight-digit, byte-swapped password representation. */
	if (mmio_read_32(RMA_DEPLOYED_PASSWORD) != bswap32(password)) {
		ret = -EPERM;
		goto out;
	}
	*(volatile uint32_t *)&password = 0U;
#endif
	if (!rma_supported()) {
		ret = -EPERM;
		goto out;
	}
	/* A programming timeout can leave fuse state uncertain: never resume boot. */
	ret = ma35d1_otp_program(U(0x108), U(0x7));
	if (ret != 0) {
		ERROR("RMA PLM programming failed: %d\n", ret);
		panic();
	}
	ret = TSI_Reset();
	if (ret != 0)
		ERROR("RMA TSI reset failed: %d\n", ret);
	mmio_clrsetbits_32(SYS_IPRST0, ~U(0x8), U(0x1));
	dsbsy();
	/* PLM shadow state must be reloaded by reset before any further boot. */
	panic();
out:
#if FIP_DE_AES
	rma_clear_buffers(output_used);
#else
	*(volatile uint32_t *)&password = 0U;
#endif
	return ret;
}

static void ma35d1_try_enter_rma(void)
{
	uint32_t gpio_clock, gpio_pull;
	uint64_t deadline;
	int ret = 0;

	if (!rma_supported())
		return;
	/* This pre-DDR path and its TSI buffers require data cache disabled. */
	if ((read_sctlr_el3() & SCTLR_C_BIT) != 0U) {
		ERROR("RMA requires the early BL2 cache state\n");
		return;
	}
	generic_delay_timer_init();
	gpio_clock = mmio_read_32(CLK_SYSCLK1);
	mmio_write_32(CLK_SYSCLK1, gpio_clock | U(0x100000));
	gpio_pull = mmio_read_32(RMA_GPE_PUSEL);
	mmio_write_32(RMA_GPE_PUSEL,
		     (gpio_pull & U(0x3fffffff)) | U(0x40000000));
	ret = rma_reset_rx();
	if (ret == 0) {
		deadline = timeout_init_us(RMA_ENTRY_US);
		while (!timeout_elapsed(deadline)) {
			/* Preserve the source RX-count >=16 / RX-full trigger. */
			if ((mmio_read_32(RMA_UART_BASE + UARTFSR) & U(0xb000)) != 0U) {
				ret = enter_rma_state();
				break;
			}
		}
	}
	/* Aborted requests leave the existing pin/clock policy intact. */
	mmio_write_32(RMA_GPE_PUSEL, gpio_pull);
	mmio_write_32(CLK_SYSCLK1, gpio_clock);
	if (ret != 0)
		WARN("RMA request rejected: %d\n", ret);
}
#endif

static void __init ma35d1_save_bl2_offset(void)
{
	extern const char __MA35D1_BL2_IMAGE_END__[];
	uintptr_t image_end = (uintptr_t)__MA35D1_BL2_IMAGE_END__;
	uintptr_t trailer;
	uint32_t offset = 0;

	/* NuWriter always pads to the next 32-bit word. */
	trailer = (image_end + sizeof(uint32_t)) &
		  ~(uintptr_t)(sizeof(uint32_t) - 1U);
	if (mmio_read_32(trailer) == U(0x4e565420))
		offset = mmio_read_32(trailer + sizeof(uint32_t));

	mmio_write_32(U(0x2803fff0), offset);
	dsbsy();
}

void bl2_early_platform_setup2(u_register_t arg0 __unused,
				  u_register_t arg1 __unused,
				  u_register_t arg2 __unused,
				  u_register_t arg3 __unused)
{
	/* Capture the packaged offset before further BL2 initialization. */
	ma35d1_save_bl2_offset();

	/* Initialize the platform config for future decision making */
	ma35d1_config_setup();

	/* A previous boot's version record is invalid until this boot publishes it. */
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_MAGIC_OFFSET, 0U);
	dsbsy();

	/* Public image-version words must not retain a previous boot's data. */
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_BL2_IMAGE_OFFSET, 0U);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_FIP_IMAGE_OFFSET, 0U);

#if OTP_ANTI_ROLLBACK
	ma35d1_bl2_check_rollback();
#else
	/* No verified OTP floor is available in this build; do not reuse SRAM. */
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_BL2_OTP_OFFSET, 0U);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_FIP_OTP_OFFSET, 0U);
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_LINUX_OTP_OFFSET, 0U);
#endif

#if MA35D1_ENABLE_RMA
	ma35d1_try_enter_rma();
#endif

	ma35d1_ddr_init();

#if MA35_ANTI_ROLLBACK_AB_BOOT
	/* OTP-enabled builds already rejected a lower BL2 count before DDR. */
	mmio_write_32(MA35D1_VERSION_INFO_BASE +
		      MA35D1_VERSION_INFO_BL2_IMAGE_OFFSET, MA35_BL2_VERSION);
	NOTICE("BL2: version %u\n", (unsigned int)MA35_BL2_VERSION);
#endif

	/*
	 * Initialize Interconnect for this cluster during cold boot.
	 * No need for locks as no other CPU is active.
	 */
	ma35d1_interconnect_init();
	/*
	 * Enable coherency in Interconnect for the primary CPU's cluster.
	 */
	ma35d1_interconnect_enable();

}
