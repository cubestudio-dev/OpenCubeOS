/* SPDX-License-Identifier: Apache-2.0 */
/* Open Cube OS - 3.0.0-WP-fs-unification-rebase
 * File: ocire/shim/core_lib_i18n.h
 * Purpose: OCIRE ships a single language, so the drivers' l0_tr_() lookups
 *          are resolved locally instead of through OCOS's translation table.
 *
 * The OCOS calls pass a message KEY (e.g. "fs_ext4_ext_registered_read_only"),
 * not English text, so returning the key unchanged would print raw identifiers
 * on the recovery console - which it did until this was noticed.  The helper
 * below recognises the two key families the fs drivers use and turns the tail
 * of the key into readable words; anything else falls back to the key itself
 * so an unmapped message is visibly a key rather than silently blank.
 */
#ifndef OCIRE_SHIM_I18N_H
#define OCIRE_SHIM_I18N_H

const char *ocire_fs_tr(const char *key);
#define l0_tr_(s) ocire_fs_tr(s)

#endif /* OCIRE_SHIM_I18N_H */
