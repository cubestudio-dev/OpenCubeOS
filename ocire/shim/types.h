/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/shim/types.h
 * Purpose: map OCOS's primitive names onto OCIRE's, so the OCOS file system
 *          drivers can be compiled into the independent recovery kernel
 *          WITHOUT being copied.  The drivers are #included verbatim from
 *          ocos/services/fs/src/, so a bug fixed there is fixed here too -
 *          the same "one implementation" rule the NTFS core follows.
 */
#ifndef OCIRE_SHIM_TYPES_H
#define OCIRE_SHIM_TYPES_H

#include "ocire_types.h"

typedef unsigned long      usize;
typedef long               isize;
/* OCOS spells the signed widths i8/i16/i32/i64; OCIRE has no i8..i64 */
typedef signed char        i8;
typedef short              i16;
typedef int                i32;
typedef signed long long   i64;

#endif /* OCIRE_SHIM_TYPES_H */
