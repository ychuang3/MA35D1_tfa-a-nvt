/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * NuWriter appends padding, the image tag and offset after the raw
 * BL2 binary. Reserve space for the trailer before the BL2 stack.
 */

SECTIONS {
    .ma35d1_bl2_metadata (NOLOAD) : {
        __MA35D1_BL2_IMAGE_END__ = .;
        . = ALIGN(4) + 12;
    }
}
INSERT BEFORE .stacks;
