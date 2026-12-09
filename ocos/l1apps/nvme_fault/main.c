/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-10b - L1 app "nvme_fault". */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

int app_main(int argc, char **argv)
{ return l1svc_main(argc, argv, L1SVC_CAT_BLOCK, L1SVC_BLK_NVME_FAULT); }
