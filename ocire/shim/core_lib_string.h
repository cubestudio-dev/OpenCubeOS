/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/shim/core_lib_string.h
 * Purpose: the small string/memory helpers the OCOS fs drivers expect,
 *          implemented over OCIRE's own oc_* primitives.
 */
#ifndef OCIRE_SHIM_LIB_STRING_H
#define OCIRE_SHIM_LIB_STRING_H

#include "types.h"

void  *oc_fs_memset(void *dst, int c, usize n);
void  *oc_fs_memcpy(void *dst, const void *src, usize n);
int    oc_fs_memcmp(const void *a, const void *b, usize n);
usize  oc_fs_strlen(const char *s);
int    oc_fs_strcmp(const char *a, const char *b);
int    oc_fs_strncmp(const char *a, const char *b, usize n);
char  *oc_fs_strcpy(char *d, const char *s);
char  *oc_fs_strncpy(char *d, const char *s, usize n);
char  *oc_fs_strcat(char *d, const char *s);
int    oc_fs_strcasecmp(const char *a, const char *b);
usize  u64_to_str(u64 v, char *out);
usize  u64_to_hex(u64 v, char *out, int upper);

#define memset  oc_fs_memset
#define memcpy  oc_fs_memcpy
#define memcmp  oc_fs_memcmp
#define strlen  oc_fs_strlen
#define strcmp  oc_fs_strcmp
#define strncmp oc_fs_strncmp
#define strcpy  oc_fs_strcpy
#define strncpy oc_fs_strncpy
#define strcat  oc_fs_strcat
#define strcasecmp oc_fs_strcasecmp

#endif /* OCIRE_SHIM_LIB_STRING_H */
