/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase */
#ifndef OCIRE_SHIM_CONSOLE_H
#define OCIRE_SHIM_CONSOLE_H
void ocire_puts(const char *s);
#define screen_console_puts(s) ocire_puts(s)
#endif
