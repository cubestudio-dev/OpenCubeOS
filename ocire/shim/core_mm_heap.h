/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/shim/core_mm_heap.h
 * Purpose: route the drivers' kmalloc/kfree to OCIRE's bounded arena.
 *          OCIRE is a bare-metal kernel with no heap, so the arena is the
 *          only allocator; exhausting it returns NULL, which the drivers
 *          already treat as a clean error.
 */
#ifndef OCIRE_SHIM_MM_HEAP_H
#define OCIRE_SHIM_MM_HEAP_H

#include "types.h"

#define OCIRE_FS_ARENA_SIZE (1024u * 1024u)
void *ocire_fs_alloc(u32 len);
void  ocire_fs_free(void *p);
void  ocire_fs_arena_reset(void);

#define kmalloc(n) ocire_fs_alloc((u32)(n))
#define kfree(p)   ocire_fs_free((p))

#endif /* OCIRE_SHIM_MM_HEAP_H */
