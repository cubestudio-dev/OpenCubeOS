/* userspace stub: forward the kernel's lib_string.h to libc, plus the one
 * helper libc does not have. */
#ifndef STUB_LIB_STRING_H
#define STUB_LIB_STRING_H
#include <string.h>
#include <strings.h>
#include "types.h"
usize u64_to_str(u64 v, char *out);
#endif
