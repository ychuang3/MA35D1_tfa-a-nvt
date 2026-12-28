/*
 * Copyright (C) 2020 Nuvoton Technology Corp. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdbool.h>

#include <common/debug.h>
#include <lib/mmio.h>
#include <libfdt.h>

#include "ma35_sspcc.h"

#define MA35_SSPCC_PSSET9	0x24U
#define MA35_SSPCC_PSSET11	0x2cU
#define MA35_SSPCC_EBISSET	0x50U
#define MA35_SSPCC_GPIO_FIRST	0x60U
#define MA35_SSPCC_GPIO_LAST	0x94U
#define MA35_SSPCC_TUPLE_CELLS	3U
#define MA35_SSPCC_MAX_TUPLES	100U
#define MA35_SSPCC_FIELD_MASK	0x3U

static int ma35_sspcc_get_tuples(const void *fdt, int node, bool gpio,
			       const fdt32_t **cells)
{
	const size_t tuple_bytes = MA35_SSPCC_TUPLE_CELLS * sizeof(fdt32_t);
	const char *name = gpio ? "gpio_s" : "config";
	int len, count;

	*cells = fdt_getprop(fdt, node, name, &len);
	if (*cells == NULL) {
		if (len == -FDT_ERR_NOTFOUND)
			return 0;

		ERROR("SSPCC: cannot read %s (%d)\n", name, len);
		return -FDT_ERR_BADVALUE;
	}

	if ((len < 0) || ((size_t)len % tuple_bytes != 0U) ||
	    ((size_t)len > MA35_SSPCC_MAX_TUPLES * tuple_bytes)) {
		ERROR("SSPCC: invalid %s length (%d bytes)\n", name, len);
		return -FDT_ERR_BADVALUE;
	}

	count = (size_t)len / tuple_bytes;
	for (int i = 0; i < count; i++) {
		const fdt32_t *tuple = *cells + i * MA35_SSPCC_TUPLE_CELLS;
		uint32_t offset = fdt32_ld(&tuple[0]);
		uint32_t shift = fdt32_ld(&tuple[1]);
		uint32_t value = fdt32_ld(&tuple[2]);
		bool valid_offset;

		if (gpio) {
			valid_offset = (offset >= MA35_SSPCC_GPIO_FIRST) &&
				       (offset <= MA35_SSPCC_GPIO_LAST);
		} else {
			valid_offset = (offset <= MA35_SSPCC_PSSET9) ||
				       (offset == MA35_SSPCC_PSSET11) ||
				       (offset == MA35_SSPCC_EBISSET);
		}

		if (!valid_offset || ((offset & 3U) != 0U) ||
		    (shift > 30U) || ((shift & 1U) != 0U) ||
		    (value > MA35_SSPCC_FIELD_MASK)) {
			ERROR("SSPCC: invalid %s tuple %d\n", name, i);
			return -FDT_ERR_BADVALUE;
		}
	}

	return count;
}

static void ma35_sspcc_apply_tuples(uintptr_t base, const fdt32_t *cells,
				  int count)
{
	for (int i = 0; i < count; i++, cells += MA35_SSPCC_TUPLE_CELLS) {
		uint32_t offset = fdt32_ld(&cells[0]);
		uint32_t shift = fdt32_ld(&cells[1]);
		uint32_t value = fdt32_ld(&cells[2]);

		mmio_clrsetbits_32(base + offset, MA35_SSPCC_FIELD_MASK << shift,
				   value << shift);
	}
}

void ma35_sspcc_init(const void *fdt, size_t dtb_size,
		     const char *compatible, uintptr_t base)
{
	const fdt32_t *config = NULL, *gpio = NULL;
	int node, config_count = 0, gpio_count = 0;
	int rc = fdt_check_header(fdt);

	if ((rc < 0) || (fdt_totalsize(fdt) > dtb_size)) {
		ERROR("SSPCC: invalid device tree header or size\n");
		return;
	}

	node = fdt_node_offset_by_compatible(fdt, -1, compatible);
	if (node >= 0) {
		config_count = ma35_sspcc_get_tuples(fdt, node, false, &config);
		if (config_count < 0)
			return;

		gpio_count = ma35_sspcc_get_tuples(fdt, node, true, &gpio);
		if (gpio_count < 0)
			return;
	} else if (node == -FDT_ERR_NOTFOUND) {
		WARN("SSPCC: %s node not found\n", compatible);
	} else {
		ERROR("SSPCC: cannot find %s node (%d)\n", compatible, node);
		return;
	}

	/* Do not set GPIO to TZNS until both override lists are valid. */
	for (uint32_t offset = MA35_SSPCC_GPIO_FIRST;
	     offset <= MA35_SSPCC_GPIO_LAST; offset += sizeof(uint32_t))
		mmio_write_32(base + offset, 0x55555555U);

	ma35_sspcc_apply_tuples(base, config, config_count);
	ma35_sspcc_apply_tuples(base, gpio, gpio_count);
}
