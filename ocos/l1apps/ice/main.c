/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP-11a - L1 app "ice".
 *
 * One command = one app = one folder.  This app is the ring-3 half of
 * the `ice` command: the service body (numbered L1SVC_NIC_ICE) lives in
 * the L0 "nic" service; the call itself is the exact ush svc_cmd_run()
 * semantics carried over (256-byte argument line joined from argv,
 * 4096-byte text result).
 *
 * `ice` reports the E810 driver's scope: identification, admin queue,
 * MAC, MSI-X and RSS configuration are implemented; the LAN datapath is
 * NOT, and the command says so rather than printing invented counters. */
#include "l1_api_syscall.h"
#include "l1_svc_ops.h"

int app_main(int argc, char **argv)
{ return l1svc_main(argc, argv, L1SVC_CAT_NIC, L1SVC_NIC_ICE); }
