/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/* Open Cube OS 3.0.0-WP04 - L1 app "ifconfig".
 * Moved verbatim from the ush `ifconfig` builtin: network interface info via the kernel
 * NETCMD bridge (SYS_NETCMD).  WP-runtime-hardening i18n: the failure
 * tail renders through tr_() (argv[0] prefix stays the command word).
 *
 * WP-11b: "ifconfig hw <aa:bb:cc:dd:ee:ff" hands its arguments to the
 * kernel body, which writes the station address of the active NIC; with
 * any other (or no) arguments the command still reports the status. */
#include "l1_api_syscall.h"

int app_main(int argc, char **argv) {
    static char nout[4096];
    static char args[256];
    const char *arg = 0;
    if (argc >= 2 && strcmp_(argv[1], "hw") == 0) {
        int len = 0;
        for (int i = 1; i < argc; i++) {
            for (const char *p = argv[i]; *p && len < (int)sizeof(args) - 2; p++) args[len++] = *p;
            if (len < (int)sizeof(args) - 2 && i + 1 < argc) args[len++] = ' ';
        }
        args[len] = 0;
        if (len > 0) arg = args;
    }
    long rc = sys_netcmd(NETCMD_IFCONFIG, arg, nout, (long)sizeof(nout));
    if (rc < 0) {
        puts_(argv[0]);
        puts_(tr_("ifcfg_bridge_unavail"));
        return 0;
    }
    puts_(nout);
    return 0;
}
