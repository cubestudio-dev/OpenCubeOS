/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-10c - L1 app "virtio_blk_stress".
 *
 * GB-level virtio-blk stress with byte-exact verification, over whichever
 * transport the driver negotiated (VIRTIO 1.2 Modern capabilities or the
 * Legacy I/O-port window).  The service body (numbered
 * L1SVC_BLK_VIRTIO_STRESS) lives in the L0 "block" service. */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

int app_main(int argc, char **argv)
{ return l1svc_main(argc, argv, L1SVC_CAT_BLOCK, L1SVC_BLK_VIRTIO_STRESS); }
