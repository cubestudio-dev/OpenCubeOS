/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-10c - L1 app "scsi_stress".
 *
 * GB-level SCSI stress with byte-exact verification, driven through
 * READ(10)/WRITE(10) down to the HBA backend (SCRIPTS on the LSI53C895A).
 * The service body (numbered L1SVC_BLK_SCSI_STRESS) lives in the L0
 * "block" service. */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

int app_main(int argc, char **argv)
{ return l1svc_main(argc, argv, L1SVC_CAT_BLOCK, L1SVC_BLK_SCSI_STRESS); }
