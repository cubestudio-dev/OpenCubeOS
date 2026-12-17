/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-11a - L1 app "nic_thru".
 *
 * One command = one app = one folder.  This app is the ring-3 half of
 * the `nic_thru` command: the service body (numbered
 * L1SVC_NET_NIC_THRU) lives in the L0 "net" service; the call itself is
 * the exact ush svc_cmd_run() semantics carried over (256-byte argument
 * line joined from argv, 4096-byte text result).
 *
 * Spec 4.9 throughput stress.  Two shapes are required:
 *   nic_thru                     -> 1 stream  x 64 MiB
 *   nic_thru 10.0.2.2 8901 16 4  -> 4 streams x 16 MiB
 * Every received byte is verified against the deterministic pattern, so
 * the integrity verdict never depends on transfer speed. */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

int app_main(int argc, char **argv)
{ return l1svc_main(argc, argv, L1SVC_CAT_NET, L1SVC_NET_NIC_THRU); }
