/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-10b - L1 app "nvme_status".
 *
 * The service body lives in the L0 "block" service; this is the ring-3 half
 * (one command = one app = one folder), a thin l1svc_main() wrapper. */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

int app_main(int argc, char **argv)
{ return l1svc_main(argc, argv, L1SVC_CAT_BLOCK, L1SVC_BLK_NVME_STATUS); }
