/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 cubestudio-dev <cubestudio@qq.com> */
/*
 * Open Cube OS - WP-09-fix5
 * File: kernel/ota/ota_update.c
 * Purpose: online update check (checkupdate) over HTTP or HTTPS.
 *
 * Transport is chosen by the ota_update_url scheme from /etc/opencube.conf:
 *   https://... -> TLS 1.2 client (net_tls_https_get)
 *   http://...  -> plain TCP + HTTP/1.0 GET (net_socket/net_connect/...)
 *   other       -> OC_UPDATE_E_PREFIX
 *
 * All buffers used while receiving live on the heap / contiguous physical
 * pages - kernel thread stacks are one page (4096 bytes) and must never
 * hold response buffers (WP-09-FIX BUG-002 lesson).
 */
#include "svc_selfhost_update.h"
#include "svc_selfhost_ab.h"
#include "svc_selfhost_ext.h"   /* 3.0.0-WP03: was l1_ext.h, split into selfhost */
#include "core_lib_config.h"
#include "svc_net_core.h"
#include "svc_net_tls.h"
#include "core_mm_heap.h"
#include "core_mm_pmm.h"
#include "core_sched.h"
#include "core_timer.h"
#include "core_console_screen.h"
#include "core_lib_log.h"
#include "core_lib_i18n.h"   /* P2A-L0-I18N: disp_lang_get + DISP_LANG_ZH */
#include "core_i18n_res.h"   /* P2A-L0-I18N: get_text(MSG_UPD_CHANGES_LABEL) */

/* BUG-0347: comparison helper shared by the check and --status paths
 * (defined below, after its string helpers). */
static int ota_update_remote_is_newer(const char *remote_ver, u64 remote_build);
#include "core_lib_string.h"
#include "svc_time_rtc.h"    /* core_rtc_unix_now: manifest cache-busting (K-03) */

#include <stdint.h>
#include "version_gen.h"   /* WP-10-tui-qa: version recompile trigger (Makefile note) */

/* ------------------------------------------------------------------ */
/* URL parsing                                                         */
/* ------------------------------------------------------------------ */

/* Parse scheme://host[:port][/path].  Returns 0 on success,
 * OC_UPDATE_E_PREFIX when the scheme is neither http:// nor https://. */
int ota_update_url_parse(const char *url, ota_update_url_t *out) {
    if (!url || !out) return OC_UPDATE_E_PREFIX;
    out->use_tls = 0;
    out->port = 0;
    out->host[0] = 0;
    out->path[0] = 0;

    const char *p = url;
    if (strncmp(p, "https://", 8) == 0) {
        out->use_tls = 1;
        out->port = 443;
        p += 8;
    } else if (strncmp(p, "http://", 7) == 0) {
        out->use_tls = 0;
        out->port = 80;
        p += 7;
    } else {
        return OC_UPDATE_E_PREFIX;
    }

    int i = 0;
    while (p[i] && p[i] != '/' && p[i] != ':' && i < (int)sizeof(out->host) - 1) {
        out->host[i] = p[i];
        i++;
    }
    out->host[i] = 0;
    if (out->host[0] == 0) return OC_UPDATE_E_PREFIX;

    if (p[i] == ':') {
        i++;
        int pd = 0;
        while (p[i] >= '0' && p[i] <= '9') {
            pd = pd * 10 + (p[i] - '0');
            i++;
        }
        if (pd > 0 && pd < 65536) out->port = pd;
    }
    if (p[i] == '/') {
        int j = 0;
        while (p[i] && j < (int)sizeof(out->path) - 1) out->path[j++] = p[i++];
        out->path[j] = 0;
    } else {
        strcpy(out->path, "/");
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* JSON field extraction (top-level string fields, ASCII only)         */
/* ------------------------------------------------------------------ */

/* Find "key" : "value" in a flat JSON object and copy value (handling
 * simple backslash escapes by taking the next character literally).
 * Returns 0 on success, -1 when key/value not found, -8 when value does
 * not fit out.  This is a deliberately scoped parser: the update manifest
 * is a flat object (documented in docs/CONFIG.md); it is not a general
 * JSON parser. */
int ota_update_json_string(const char *json, const char *key,
                          char *out, int outlen) {
    if (!json || !key || !out || outlen <= 0) return -8;
    int klen = 0;
    while (key[klen]) klen++;

    const char *p = json;
    while ((p = strchr(p, '"')) != NULL) {
        p++;                                   /* past opening quote */
        if (strncmp(p, key, klen) == 0 && p[klen] == '"') {
            const char *q = p + klen + 1;
            while (*q == ' ' || *q == ':' || *q == '\t' || *q == '\r' ||
                   *q == '\n') q++;
            if (*q != '"') return -1;
            q++;                               /* past opening quote of value */
            int n = 0;
            while (*q && *q != '"') {
                char c = *q;
                if (c == '\\' && q[1]) {       /* escape: take next char literally */
                    q++;
                    c = *q;
                }
                if (n >= outlen - 1) return -8;
                out[n++] = c;
                q++;
            }
            if (*q != '"') return -1;          /* unterminated value */
            out[n] = 0;
            return 0;
        }
        /* not our key: skip to end of this string */
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
    }
    return -1;
}

/* P2D3C (spec 4.6): the bilingual "description" object.  The manifest
 * may carry, ONE nesting level under the top-level "description" key,
 *
 *     "description": { "en": "<full English changelog>",
 *                      "zh": "<full Simplified-Chinese changelog>" }
 *
 * This helper extracts the per-language member string in the same
 * deliberately scoped style as ota_update_json_string (escape-aware
 * value copy, no general JSON parser): locate the "description" key,
 * enter its object, then walk the object's own "key": "value" pairs
 * (string values; non-string members are skipped) until `lang` is
 * found or the object closes.  Returns 0 on success, -1 when the
 * object or the language member is absent (or not a string), -8 when
 * the value does not fit out. */
int ota_update_json_desc(const char *json, const char *lang,
                         char *out, int outlen) {
    if (!json || !lang || !out || outlen <= 0) return -8;
    int llen = 0;
    while (lang[llen]) llen++;

    const char *p = json;
    while ((p = strchr(p, '"')) != NULL) {
        p++;                                   /* past opening quote */
        if (strncmp(p, "description", 11) == 0 && p[11] == '"') {
            const char *q = p + 12;
            while (*q == ' ' || *q == ':' || *q == '\t' || *q == '\r' ||
                   *q == '\n') q++;
            if (*q != '{') return -1;          /* not an object value */
            q++;
            /* walk the object's "key": "value" members */
            for (;;) {
                while (*q == ' ' || *q == ',' || *q == '\t' || *q == '\r' ||
                       *q == '\n') q++;
                if (*q == 0) return -1;        /* unterminated object */
                if (*q == '}') return -1;      /* closed: lang absent */
                if (*q != '"') return -1;      /* not a string key */
                q++;
                int k = 0;
                while (q[k] && q[k] != '"') k++;   /* key span */
                int match = (k == llen && strncmp(q, lang, llen) == 0);
                q += k;
                if (*q != '"') return -1;      /* unterminated key */
                q++;
                while (*q == ' ' || *q == ':' || *q == '\t' || *q == '\r' ||
                       *q == '\n') q++;
                if (*q != '"') {
                    /* non-string member (number/bool/null): skip it */
                    while (*q && *q != ',' && *q != '}') q++;
                    if (match) return -1;      /* lang member not a string */
                    continue;
                }
                q++;                           /* past opening quote of value */
                if (match) {
                    int n = 0;
                    while (*q && *q != '"') {
                        char c = *q;
                        if (c == '\\' && q[1]) {   /* escape: literal */
                            q++;
                            c = *q;
                        }
                        if (n >= outlen - 1) return -8;
                        out[n++] = c;
                        q++;
                    }
                    if (*q != '"') return -1;  /* unterminated value */
                    out[n] = 0;
                    return 0;
                }
                /* not our member: skip the value string (escape-aware) */
                while (*q && *q != '"') {
                    if (*q == '\\' && q[1]) q++;
                    q++;
                }
                if (*q != '"') return -1;      /* unterminated value */
                q++;
            }
        }
        /* not our key: skip to end of this string */
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* HTTP / HTTPS GET (body only)                                        */
/* ------------------------------------------------------------------ */

/* Extract a response header value (case-insensitive name match) from an
 * HTTP response header block.  Returns 0 and copies the value (leading
 * whitespace trimmed, NUL-terminated, truncated to cap) when found,
 * -1 when the header is absent. */
static int ota_update_http_header_get(const char *hdr, int hdr_len, const char *name,
                           char *out, int cap) {
    if (!hdr || !name || !out || cap <= 0) return -1;
    int nlen = (int)strlen(name);
    for (int k = 0; k + nlen + 1 < hdr_len; k++) {
        if (k != 0 && hdr[k - 1] != '\n') continue;   /* line start only */
        int m = 0;
        while (m < nlen) {
            char a = hdr[k + m], b = name[m];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            m++;
        }
        if (m != nlen || hdr[k + nlen] != ':') continue;
        int v = k + nlen + 1;
        while (v < hdr_len && (hdr[v] == ' ' || hdr[v] == '\t')) v++;
        int e = v;
        while (e < hdr_len && hdr[e] != '\r' && hdr[e] != '\n') e++;
        int len = e - v;
        if (len > cap - 1) len = cap - 1;
        for (int i = 0; i < len; i++) out[i] = hdr[v + i];
        out[len] = 0;
        return 0;
    }
    return -1;
}

/* Parse the status code from a "HTTP/1.x NNN ..." status line. */
static int ota_update_http_status_code(const char *hdr) {
    const char *sp = hdr;
    while (*sp && *sp != ' ') sp++;
    while (*sp == ' ') sp++;
    int code = 0;
    while (*sp >= '0' && *sp <= '9') code = code * 10 + (*sp++ - '0');
    return code;
}

/* WP-11b-fix5 (K-03): the manifests have FIXED names (update.json,
 * update-v2.json) and are served through a CDN / proxies that answer
 * from cache for up to the resource's max-age (the site sends 600 s).
 * After a release the cached manifest still names the package of the
 * release before, whose site path has moved - the client then fetched a
 * 404 for a freshly renamed asset. A per-request query (the unix clock)
 * makes every fetch a distinct resource for every conforming cache, so
 * the check always sees the manifest as published, never a cached copy.
 * A configured URL that already carries a query is extended with '&'. */
static void ota_update_url_fresh(const char *url, char *out, int cap) {
    int n = 0;
    while (url[n] && n < cap - 28) {
        out[n] = url[n];
        n++;
    }
    if (n > 0 && out[n - 1] == '/') n--;         /* ".../update.json/" */
    char sep = '?';
    for (int k = 0; k < n; k++) if (out[k] == '?') { sep = '&'; break; }
    out[n++] = sep;
    out[n++] = '_';
    out[n++] = '=';
    /* decimal unix seconds, written without a library */
    u64 t = (u64)core_rtc_unix_now();
    char tmp[20];
    int d = 0;
    do {
        tmp[d++] = (char)('0' + (t % 10u));
        t /= 10u;
    } while (t && d < (int)sizeof(tmp));
    while (d > 0 && n < cap - 1) out[n++] = tmp[--d];
    out[n] = 0;
}

/* Fetch url, copy the response body into body (NUL-terminated).
 * Follows up to 3 HTTP redirects (301/302/303/307/308 with an absolute
 * Location URL - github.com release downloads respond 302 to a CDN
 * host, so without this every `update` download failed).
 * Returns body length >= 0, or OC_UPDATE_E_* negative code. */
static int ota_update_http_get_body(const char *url, char *body, int body_cap) {
    static char cur_url[2048];   /* static: CDN redirect URLs reach ~1.4 KB; single-threaded shell */
    {
        int n = 0;
        while (url[n] && n < (int)sizeof(cur_url) - 1) {
            cur_url[n] = url[n];
            n++;
        }
        cur_url[n] = 0;
    }

    for (int hop = 0; hop < 4; hop++) {
        ota_update_url_t u;
        int rc = ota_update_url_parse(cur_url, &u);
        if (rc != 0) return rc;

        /* Resolve host: dotted-quad first, then DNS. */
        u32 ip = net_parse_ip(u.host);
        if (ip == 0) {
            if (net_dns_resolve(u.host, &ip) != 0) return OC_UPDATE_E_DNS;
        }

        if (u.use_tls) {
            /* HTTPS via the TLS 1.2 client (16 KiB contiguous pages, as wget). */
            enum { TLS_BUFSZ = 16384 };
            u8 *resp = (u8 *)(uintptr_t)mem_pmm_alloc_contig(TLS_BUFSZ / PMM_PAGE_SIZE);
            if (!resp) return OC_UPDATE_E_BUFSIZE;
            /* P2fix4 BUG-0228: net_tls_https_get returns -1 not only for
             * connect/handshake failures but ALSO when the response body
             * was truncated (premature EOF, no close_notify) — the
             * existing n <= 0 gate below therefore refuses a partial body
             * instead of parsing it as a valid manifest. */
            int n = net_tls_https_get(ip, (u16)u.port, u.host, u.path, resp, TLS_BUFSZ);
            if (n <= 0) {
                for (int pg = 0; pg < TLS_BUFSZ / PMM_PAGE_SIZE; pg++)
                    mem_pmm_free_frame((u64)(uintptr_t)resp + (u64)pg * PMM_PAGE_SIZE);
                return OC_UPDATE_E_CONNECT;
            }
            /* strip headers */
            int body_start = 0;
            for (int k = 0; k < n - 3; k++) {
                if (resp[k] == '\r' && resp[k + 1] == '\n' &&
                    resp[k + 2] == '\r' && resp[k + 3] == '\n') {
                    body_start = k + 4;
                    break;
                }
            }
            if (body_start == 0) {
                for (int pg = 0; pg < TLS_BUFSZ / PMM_PAGE_SIZE; pg++)
                    mem_pmm_free_frame((u64)(uintptr_t)resp + (u64)pg * PMM_PAGE_SIZE);
                return OC_UPDATE_E_HTTP;
            }
            int code = ota_update_http_status_code((const char *)resp);
            if (code == 301 || code == 302 || code == 303 ||
                code == 307 || code == 308) {
                char loc[2048];
                int hr = ota_update_http_header_get((const char *)resp, body_start,
                                         "location", loc, (int)sizeof(loc));
                for (int pg = 0; pg < TLS_BUFSZ / PMM_PAGE_SIZE; pg++)
                    mem_pmm_free_frame((u64)(uintptr_t)resp + (u64)pg * PMM_PAGE_SIZE);
                if (hr != 0) return OC_UPDATE_E_HTTP;   /* no Location */
                int m = 0;
                while (loc[m] && m < (int)sizeof(cur_url) - 1) {
                    cur_url[m] = loc[m];
                    m++;
                }
                cur_url[m] = 0;
                continue;                               /* follow redirect */
            }
            if (code < 200 || code > 299) {
                for (int pg = 0; pg < TLS_BUFSZ / PMM_PAGE_SIZE; pg++)
                    mem_pmm_free_frame((u64)(uintptr_t)resp + (u64)pg * PMM_PAGE_SIZE);
                return OC_UPDATE_E_HTTP;
            }
            int blen = n - body_start;
            if (blen > body_cap - 1) blen = body_cap - 1;
            for (int i = 0; i < blen; i++) body[i] = (char)resp[body_start + i];
            body[blen] = 0;
            for (int pg = 0; pg < TLS_BUFSZ / PMM_PAGE_SIZE; pg++)
                mem_pmm_free_frame((u64)(uintptr_t)resp + (u64)pg * PMM_PAGE_SIZE);
            return blen;
        }

        /* Plain HTTP over a TCP socket. */
        int sock = net_socket(SOCK_TCP);
        if (sock < 0) return OC_UPDATE_E_CONNECT;
        if (net_connect(sock, ip, (u16)u.port) < 0) {
            net_close(sock);
            return OC_UPDATE_E_CONNECT;
        }

        char request[2048];   /* P0fix2 BUG-0038 (A5-03): was 256, while
                               * u.path alone can legally carry a 1663-byte
                               * CDN redirect path (see ota_update.h); the
                               * old strcat chain overflowed by up to ~1.4KB */
        {
            int need = 4 + (int)strlen(u.path) + 17 + (int)strlen(u.host) + 38 + 1;
            if (need > (int)sizeof(request)) {
                net_close(sock);
                return OC_UPDATE_E_BUFSIZE;
            }
        }
        strcpy(request, "GET ");
        strcat(request, u.path);
        strcat(request, l0_tr_("net_core_http_host"));
        strcat(request, u.host);
        strcat(request, l0_tr_("selfhost_update_user_agent_opencube_checkupdate"));
        net_send(sock, request, strlen(request));

        /* Buffer must hold a full TLS record / long header block:
         * github.com's 302 redirect headers alone are ~5.3 KB, and a
         * record that does not fit the buffer is truncated by net_tls_recv
         * (its tail is dropped), losing the \r\n\r\n terminator. */
        enum { RBUF_CAP = 20480 };
        char *rbuf = (char *)kmalloc(RBUF_CAP);
        if (!rbuf) { net_close(sock); return OC_UPDATE_E_BUFSIZE; }

        int total = 0, header_end = -1, content_length = -1;
        u64 start = core_timer_ticks();
        /* Phase 1: headers. */
        while (header_end < 0) {
            if (core_timer_ticks() - start > 500) {   /* ~5 s, same budget as DNS */
                kfree(rbuf); net_close(sock);
                return OC_UPDATE_E_TIMEOUT;
            }
            int n = net_recv(sock, rbuf + total, RBUF_CAP - 1 - total);
            /* WP-11b-realtek-wired-nic-fix5: net_recv() answers -1 for
             * "no data yet" - its normal short-wait outcome (see wget()
             * in the net service, WP-11a BUG-WP11A-12) - and 0 only when
             * the peer closed the connection.  Until this change the first
             * empty window ended the check with "no response (timeout)"
             * although the server had answered: the A/B chain battery
             * (wizard step 5/5) failed on every run after the download
             * path had been fixed the same way in WP-severe-fix-and-
             * closure.  An empty window retries; the 5 s idle budget
             * above still ends a silent peer. */
            if (n < 0) continue;
            if (n == 0) {
                kfree(rbuf); net_close(sock);
                return OC_UPDATE_E_TIMEOUT;
            }
            total += n;
            rbuf[total] = 0;
            for (int k = 0; k <= total - 4; k++) {
                if (rbuf[k] == '\r' && rbuf[k + 1] == '\n' &&
                    rbuf[k + 2] == '\r' && rbuf[k + 3] == '\n') {
                    header_end = k;
                    break;
                }
            }
        }

        /* Status code from the first line: HTTP/1.x NNN */
        int code = ota_update_http_status_code(rbuf);
        if (code == 301 || code == 302 || code == 303 ||
            code == 307 || code == 308) {
            char loc[2048];
            int hr = ota_update_http_header_get(rbuf, header_end,
                                     "location", loc, (int)sizeof(loc));
            kfree(rbuf);
            net_close(sock);
            if (hr != 0) return OC_UPDATE_E_HTTP;   /* no Location */
            int m = 0;
            while (loc[m] && m < (int)sizeof(cur_url) - 1) {
                cur_url[m] = loc[m];
                m++;
            }
            cur_url[m] = 0;
            continue;                               /* follow redirect */
        }
        if (code < 200 || code > 299) {
            kfree(rbuf); net_close(sock);
            return OC_UPDATE_E_HTTP;
        }

        /* Content-Length (optional). */
        for (int k = 0; k <= header_end - 16; k++) {
            if (strncmp(rbuf + k, "Content-Length:", 15) == 0) {
                content_length = 0;
                const char *cp = rbuf + k + 15;
                while (*cp == ' ') cp++;
                while (*cp >= '0' && *cp <= '9')
                    content_length = content_length * 10 + (*cp++ - '0');
                break;
            }
        }

        /* Phase 2: receive the rest of the body (into rbuf at
         * body_start + blen, i.e. where the next body byte belongs). */
        int body_start = header_end + 4;
        int blen = total - body_start;
        u64 t1 = core_timer_ticks();
        while (blen < body_cap - 1 &&
               (content_length < 0 || blen < content_length)) {
            if (core_timer_ticks() - t1 > 500) break;   /* no more data coming */
            int room = RBUF_CAP - 1 - (body_start + blen);
            if (room <= 0) break;
            int n = net_recv(sock, rbuf + body_start + blen, room);
            /* same rule as phase 1 (WP-11b-realtek-wired-nic-fix5): an
             * empty window keeps waiting within the 5 s budget; only a
             * closed connection ends the body early */
            if (n < 0) continue;
            if (n == 0) break;
            blen += n;
        }
        net_close(sock);

        int copy = blen;
        if (copy > body_cap - 1) copy = body_cap - 1;
        for (int i = 0; i < copy; i++) body[i] = rbuf[body_start + i];
        body[copy] = 0;
        kfree(rbuf);
        return copy;
    }
    return OC_UPDATE_E_HTTP;   /* too many redirects */
}

/* ------------------------------------------------------------------ */
/* changes v2 (long changelog, dual-manifest protocol)                 */
/* ------------------------------------------------------------------ */

/* Server-side compatibility protocol ("Plan D", rule 8: stay compatible
 * with old versions without losing the new-version experience):
 *
 *   /update.json      SHORT "changes" (<= 127 bytes) so OLD kernels
 *                     (WP-09: 128-byte buffer + hard error on overflow)
 *                     keep parsing the manifest, plus an OPTIONAL
 *                     "changes_v2_url" string field pointing at the
 *                     long-changelog manifest.
 *   /update-v2.json   the same manifest with the FULL-LENGTH "changes".
 *
 * New kernels (WP-10a+/WP-10c with this protocol) fetch changes_v2_url
 * after the base manifest parses and upgrade out->changes in place.
 * Every failure on this path (missing field, non-absolute URL, network
 * error, parse error) silently keeps the short value: "changes" is
 * display-only and must never fail the check itself. */

/* Extract the changes_v2_url field from a manifest body.  Returns 0 and
 * fills url (NUL-terminated, truncated to cap) when the field is present,
 * -1 when the field is missing or empty. */
int ota_update_changes_v2_url(const char *body, char *url, int cap) {
    if (!body || !url || cap <= 0) return -1;
    if (ota_update_json_string(body, "changes_v2_url", url, cap) != 0)
        return -1;
    if (url[0] == 0) return -1;
    return 0;
}

/* Pick the long changelog out of a fetched v2 manifest body.  The
 * canonical field name is "changes" (docs/CONFIG.md, WP-10a..WP-10c
 * manifests); WP-10d briefly shipped it as "changes_full", so BOTH are
 * accepted - "changes" wins when both are present.  P2D3C (spec 4.6):
 * when the console locale is zh and the body carries the bilingual
 * "description" object with a non-empty "zh" member, THAT text wins
 * (the zh user reads the zh changelog); every other case keeps the
 * flat-field behavior below byte-for-byte.  Returns 0 and fills out
 * (NUL-terminated, truncated to cap), -8 when a present value is too
 * large for cap, -1 when neither field yields a non-empty value.
 * Pure parser: no network, unit-testable. */
static int v2_pick_changes(const char *v2body, char *out, int cap) {
    if (!v2body || !out || cap <= 0) return -1;
    /* P2D3C: zh locale + description.zh -> the zh changelog (spec 4.6).
     * Absent/empty description falls through to the flat fields; a
     * too-large value also falls through so the flat path can decide
     * (it propagates its own -8 when the long text exceeds cap). */
    if (disp_lang_get() == DISP_LANG_ZH &&
        ota_update_json_desc(v2body, "zh", out, cap) == 0 && out[0] != 0)
        return 0;
    static const char *const keys[] = { "changes", "changes_full" };
    for (int k = 0; k < 2; k++) {
        int r = ota_update_json_string(v2body, keys[k], out, cap);
        if (r == 0) {
            if (out[0] != 0) return 0;   /* long value under this name */
            continue;                    /* empty value: try next name */
        }
        if (r == -8) return -8;          /* value too large: propagate */
        /* r == -1: field absent under this name, try the next */
    }
    return -1;
}

/* Fetch the changes-v2 manifest at v2url and copy its long changelog
 * ("changes" or "changes_full" field) into out (outcap bytes,
 * truncated to fit).  Only absolute http:// or https:// URLs are
 * accepted - anything else is ignored.  Returns 0 when out was
 * upgraded, -1 when the URL was rejected, or the OC_UPDATE_E_*
 * transport code of a failed fetch.  Never modifies out unless the
 * long value was parsed successfully. */
int ota_update_fetch_changes_v2(const char *v2url, char *out, int outcap) {
    if (!v2url || !out || outcap <= 0) return -1;
    if (strncmp(v2url, "http://", 7) != 0 &&
        strncmp(v2url, "https://", 8) != 0)
        return -1;                             /* not an absolute URL */

    char *v2body = (char *)kmalloc(2048);
    if (!v2body) return OC_UPDATE_E_BUFSIZE;
    char v2fresh[192 + 32];
    ota_update_url_fresh(v2url, v2fresh, (int)sizeof(v2fresh));   /* cache-busted (K-03) */
    int blen = ota_update_http_get_body(v2fresh, v2body, 2048);
    int rc = (blen >= 0) ? -1 : blen;          /* blen<0: transport error */
    if (blen >= 0) {
        char *tmp = (char *)kmalloc(1024);
        if (tmp) {
            if (v2_pick_changes(v2body, tmp, 1024) == 0) {
                int n = 0;
                while (tmp[n] && n < outcap - 1) { out[n] = tmp[n]; n++; }
                out[n] = 0;
                rc = 0;
            }
            kfree(tmp);
        } else {
            rc = OC_UPDATE_E_BUFSIZE;
        }
    }
    kfree(v2body);
    return rc;
}

/* Plan D step for a parsed base manifest: when body offers a usable
 * changes_v2_url, fetch the long changelog and upgrade changes in place.
 * Silent best-effort: any failure keeps the short value. */
static void ota_update_apply_changes_v2(const char *body, char *changes,
                                    int changescap) {
    char v2url[192];
    if (ota_update_changes_v2_url(body, v2url, (int)sizeof(v2url)) != 0)
        return;
    (void)ota_update_fetch_changes_v2(v2url, changes, changescap);
}

/* P2D3C (spec 4.6): best-effort fill of the zh display buffer from the
 * BASE manifest's bilingual description object (the same object also
 * rides update-v2.json, so the v2 upgrade path sees it through
 * v2_pick_changes).  Display-only semantics identical to the flat
 * "changes" field: a value larger than outcap is parsed through a heap
 * buffer and TRUNCATED (never the 4 KiB kernel thread stack, never a
 * check failure); absence leaves out untouched. */
static void ota_update_fill_changes_zh(const char *body, char *out,
                                       int outcap) {
    int r = ota_update_json_desc(body, "zh", out, outcap);
    if (r != -8) return;                     /* 0 filled / -1 absent */
    char *tmp = kmalloc(1024);
    if (!tmp) return;
    if (ota_update_json_desc(body, "zh", tmp, 1024) == 0) {
        memcpy(out, tmp, outcap - 1);
        out[outcap - 1] = 0;
    }
    kfree(tmp);
}

/* ------------------------------------------------------------------ */
/* public API                                                          */
/* ------------------------------------------------------------------ */

int ota_update_check(ota_update_info_t *out) {
    if (out) {
        out->version[0] = 0;
        out->time[0] = 0;
        out->changes[0] = 0;
        out->changes_zh[0] = 0;
    }

    /* 1. read ota_update_url.
     * Documented semantics: a MISSING CONFIG FILE is an error
     * (OC_UPDATE_E_CONFIG) so the user gets an explicit prompt; a
     * missing/empty key falls back to the built-in default URL. */
    char url[OC_CONFIG_VAL_MAX];
    int crc = lib_config_read(OC_CONFIG_KEY_URL, url, sizeof(url));
    if (crc == OC_CONFIG_E_NOFILE) return OC_UPDATE_E_CONFIG;
    if (crc == OC_CONFIG_E_NOKEY || crc == OC_CONFIG_E_TOOLONG) {
        lib_config_read_default(OC_CONFIG_KEY_URL, url, sizeof(url),
                               lib_config_default_url());
    } else if (crc != 0) {
        return OC_UPDATE_E_CONFIG;
    }

    /* 2. fetch manifest body (scheme decides HTTP vs HTTPS); fetched
     * cache-busted (K-03), never from a CDN's stale copy */
    char body[2048];
    char url_fresh[OC_CONFIG_VAL_MAX + 32];
    ota_update_url_fresh(url, url_fresh, (int)sizeof(url_fresh));
    int blen = ota_update_http_get_body(url_fresh, body, (int)sizeof(body));
    if (blen < 0) return blen;

    /* 3. parse JSON fields */
    if (!out) return OC_UPDATE_OK;
    int r1 = ota_update_json_string(body, "version", out->version,
                             (int)sizeof(out->version));
    int r2 = ota_update_json_string(body, "time", out->time,
                             (int)sizeof(out->time));
    int r3 = ota_update_json_string(body, "changes", out->changes,
                             (int)sizeof(out->changes));
    if (r3 == -8) {
        /* changes is display-only: a longer server-side changelog must
         * not fail the whole check.  Re-parse into a heap buffer and
         * truncate (heap, never the 4 KiB kernel thread stack). */
        char *tmp = kmalloc(1024);
        if (tmp) {
            if (ota_update_json_string(body, "changes", tmp, 1024) == 0) {
                memcpy(out->changes, tmp, sizeof(out->changes) - 1);
                out->changes[sizeof(out->changes) - 1] = 0;
                r3 = 0;
            }
            kfree(tmp);
        }
        /* kmalloc failure or still unparsable: keep r3 != 0 so the
         * caller sees the error - never silently report success with
         * garbage in out->changes. */
    }
    if (r1 != 0 || out->version[0] == 0) return OC_UPDATE_E_JSON;
    if (r2 != 0 || r3 != 0) return OC_UPDATE_E_JSON;

    /* Plan D: the base manifest parsed.  When it offers a long-changelog
     * URL, upgrade the display-only changes value in place (best-effort,
     * never fails the check). */
    ota_update_apply_changes_v2(body, out->changes, (int)sizeof(out->changes));

    /* P2D3C (spec 4.6): best-effort zh changelog from the base
     * manifest's description object (display-only; every failure -
     * absent object, empty member, oversized text - silently leaves
     * changes_zh empty and zh display falls back to changes). */
    ota_update_fill_changes_zh(body, out->changes_zh,
                               (int)sizeof(out->changes_zh));

    /* 4. compare versions (BUG-0347: numeric build id when available,
     * git-describe descendant aware string fallback otherwise) */
    {
        u64 remote_build = 0;
        if (ota_update_json_uint(body, "build", &remote_build) != 0)
            remote_build = 0;
        if (ota_update_remote_is_newer(out->version, remote_build)) {
            ota_update_cache_check(OC_UPDATE_NEW, out->version);
            return OC_UPDATE_NEW;
        }
        ota_update_cache_check(OC_UPDATE_OK, out->version);
        return OC_UPDATE_OK;
    }
}

/* Parse a non-negative decimal JSON number ("key": 12345).  Returns 0
 * on success, -1 when not found, -2 when the field is not a number. */
int ota_update_json_uint(const char *json, const char *key, u64 *out) {
    if (!json || !key || !out) return -1;
    int klen = 0;
    while (key[klen]) klen++;

    const char *p = json;
    while ((p = strchr(p, '"')) != NULL) {
        p++;
        if (strncmp(p, key, klen) == 0 && p[klen] == '"') {
            const char *q = p + klen + 1;
            while (*q == ' ' || *q == ':' || *q == '\t' || *q == '\r' ||
                   *q == '\n') q++;
            if (*q < '0' || *q > '9') return -2;
            u64 v = 0;
            while (*q >= '0' && *q <= '9') {
                /* BUG-0109 FIX: detect the u64 wrap instead of silently
                 * accepting a malicious manifest number that overflows
                 * (e.g. a huge package_size would wrap to a tiny value
                 * and defeat the download-size sanity check). */
                u64 digit = (u64)(*q - '0');
                if (v > ((u64)-1 - digit) / 10u) return -2;
                v = v * 10u + digit;
                q++;
            }
            *out = v;
            return 0;
        }
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* WP-10u: package manifest check                                      */
/* ------------------------------------------------------------------ */

int ota_update_check_pkg(ota_update_pkg_info_t *out) {
    if (out) {
        out->info.version[0] = 0;
        out->info.time[0] = 0;
        out->info.changes[0] = 0;
        out->info.changes_zh[0] = 0;
        out->package_url[0] = 0;
        out->package_sha256[0] = 0;
        out->package_size = 0;
        out->have_package = 0;
    }

    char url[OC_CONFIG_VAL_MAX];
    int crc = lib_config_read(OC_CONFIG_KEY_URL, url, sizeof(url));
    if (crc == OC_CONFIG_E_NOFILE) return OC_UPDATE_E_CONFIG;
    if (crc == OC_CONFIG_E_NOKEY || crc == OC_CONFIG_E_TOOLONG) {
        lib_config_read_default(OC_CONFIG_KEY_URL, url, sizeof(url),
                               lib_config_default_url());
    } else if (crc != 0) {
        return OC_UPDATE_E_CONFIG;
    }

    char body[2048];
    char url_fresh[OC_CONFIG_VAL_MAX + 32];   /* cache-busted (K-03) */
    ota_update_url_fresh(url, url_fresh, (int)sizeof(url_fresh));
    int blen = ota_update_http_get_body(url_fresh, body, (int)sizeof(body));
    if (blen < 0) return blen;
    if (!out) return OC_UPDATE_OK;

    int r1 = ota_update_json_string(body, "version", out->info.version,
                                   (int)sizeof(out->info.version));
    int r2 = ota_update_json_string(body, "time", out->info.time,
                                   (int)sizeof(out->info.time));
    int r3 = ota_update_json_string(body, "changes", out->info.changes,
                                   (int)sizeof(out->info.changes));
    if (r3 == -8) {
        /* display-only field: truncate via a heap buffer, never fail */
        char *tmp = kmalloc(1024);
        if (tmp) {
            if (ota_update_json_string(body, "changes", tmp, 1024) == 0) {
                memcpy(out->info.changes, tmp, sizeof(out->info.changes) - 1);
                out->info.changes[sizeof(out->info.changes) - 1] = 0;
                r3 = 0;
            }
            kfree(tmp);
        }
    }
    if (r1 != 0 || out->info.version[0] == 0) return OC_UPDATE_E_JSON;
    if (r2 != 0 || r3 != 0) return OC_UPDATE_E_JSON;

    /* Plan D: upgrade to the long changelog when the server offers one
     * (display-only, best-effort, never fails the check). */
    ota_update_apply_changes_v2(body, out->info.changes,
                            (int)sizeof(out->info.changes));

    /* P2D3C (spec 4.6): the zh changelog from the base manifest's
     * description object (display-only, best-effort). */
    ota_update_fill_changes_zh(body, out->info.changes_zh,
                               (int)sizeof(out->info.changes_zh));

    /* package fields (optional; required by the `update` command) */
    int rp = ota_update_json_string(body, "package_url", out->package_url,
                                   (int)sizeof(out->package_url));
    int rs = ota_update_json_string(body, "package_sha256",
                                   out->package_sha256,
                                   (int)sizeof(out->package_sha256));
    int rz = ota_update_json_uint(body, "package_size", &out->package_size);
    out->have_package = (rp == 0 && rs == 0 && rz == 0 &&
                         out->package_url[0] != 0);

    /* cache for update --status (BUG-0347 comparison) */
    {
        u64 remote_build2 = 0;
        if (ota_update_json_uint(body, "build", &remote_build2) != 0)
            remote_build2 = 0;
        if (ota_update_remote_is_newer(out->info.version, remote_build2)) {
            ota_update_cache_check(OC_UPDATE_NEW, out->info.version);
            return OC_UPDATE_NEW;
        }
        ota_update_cache_check(OC_UPDATE_OK, out->info.version);
        return OC_UPDATE_OK;
    }
}

/* BUG-0347 (RUNTIME): version comparison for the update check.  The old
 * check was a plain strcmp(remote, local), which reported "new version
 * available" even when the LOCAL tree was the newer one (e.g. a release
 * ISO built from a fresh tag vs a server that still serves the previous
 * release) - a permanent false alarm for the user.  The comparison now
 * runs three stages:
 *   1. numeric build ids: when both sides publish a non-zero "build"
 *      counter, the server is newer only when strictly greater;
 *   2. string equality: exact match -> current;
 *   3. git-describe descendant: a local version shaped
 *      "<server-tag>-<N>-g<hash>" (N >= 1) is a descendant of the server
 *      tag -> current.
 * Anything else is conservatively reported as "new version available"
 * (an unknown remote ordering still nudges the user, never silently
 * swallows a real update). */

/* Stage-3 helper, factored out so checkupdate_test can pin its behavior
 * with fixed inputs (the old inline shape was only exercised indirectly
 * through a live server).  Returns 1 when cur == "<remote_tag>-<N>-g<hash>"
 * (N>=1, hash >= 7 lowercase hex) - i.e. cur is a git-describe descendant
 * of remote_tag - and 0 otherwise. */
int ota_update_describe_descendant(const char *cur, const char *remote_tag) {
    usize rl = 0;
    while (remote_tag[rl]) rl++;
    if (rl == 0) return 0;
    usize i;
    for (i = 0; i < rl; i++) {
        if (cur[i] != remote_tag[i]) return 0;   /* different tag prefix */
    }
    if (cur[i] != '-') return 0;                 /* not a describe suffix */
    i++;                                          /* skip '-' */
    usize nd = 0;
    while (cur[i] >= '0' && cur[i] <= '9') { i++; nd++; }
    if (nd == 0 || nd > 8) return 0;             /* need "-<N>" */
    if (cur[i] != '-') return 0;
    i++;
    if (cur[i] != 'g') return 0;                 /* need "-g" */
    i++;
    usize nh = 0;
    while (cur[i]) {
        char ch = cur[i];
        int okhex = ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'));
        if (!okhex) return 0;
        i++;
        nh++;
    }
    if (nh < 7) return 0;                        /* g<hash> too short */
    return 1;                                    /* descendant */
}

static int ota_update_remote_is_newer(const char *remote_ver, u64 remote_build) {
    /* 1. numeric build ids */
    if (remote_build > 0 && (u64)OC_KERNEL_BUILD > 0)
        return (remote_build > (u64)OC_KERNEL_BUILD) ? 1 : 0;

    if (!remote_ver || !remote_ver[0]) return 0;
    if (strcmp(remote_ver, OC_UPDATE_CURRENT_VERSION) == 0) return 0;

    /* 3. local git-describe descendant of the server tag:
     *    CURRENT == "<remote_ver>-<digits>-g<hash>" */
    if (ota_update_describe_descendant(OC_UPDATE_CURRENT_VERSION, remote_ver))
        return 0;                                /* descendant => current */
    return 1;
}

const char *ota_update_check_strerror(int rc) {
    switch (rc) {
    case OC_UPDATE_OK:          return "up to date";
    case OC_UPDATE_NEW:         return "new version available";
    case OC_UPDATE_E_CONFIG:    return "config file missing or unreadable";
    case OC_UPDATE_E_PREFIX:    return "invalid URL prefix (must be http:// or https://)";
    case OC_UPDATE_E_DNS:       return "DNS resolution failed";
    case OC_UPDATE_E_CONNECT:   return "connect failed";
    case OC_UPDATE_E_TIMEOUT:   return "no response (timeout)";
    case OC_UPDATE_E_HTTP:      return "malformed HTTP response";
    case OC_UPDATE_E_JSON:      return "JSON parse failed";
    case OC_UPDATE_E_BUFSIZE:   return "response too large";
    default:                    return "unknown error";
    }
}

/* ---- asynchronous check (boot auto check) ------------------------- */

/* Print helper: kernel threads share the boot console (same pattern as
 * the spawn/multi test threads in kmain.c). */
static void au_print(const char *s) {
    screen_console_puts("[autoupdate] ");
    screen_console_puts(s);
    screen_console_puts("\n");
}

static void ota_update_check_thread(void *arg) {
    (void)arg;

    /* Wait up to 10 s for the network link; skip (do not block, do not
     * fail the boot) when it never comes up. */
    u64 t0 = core_timer_now_ms();
    while (net_get_link_status() != 1) {
        if (core_timer_now_ms() - t0 > 10000) {
            lib_log_info(l0_tr_("selfhost_update_autoupdate_skipped_network_not_ready"));
            return;
        }
        /* v2.0.0: park on sti;hlt for the ~50 ms slice - this path is
         * reachable from the checkupdate SVC op (int 0x80 frame); a
         * core_sched_yield there deadlocks (see cmos_rtc note). */
        for (int i = 0; i < 5; i++) __asm__ volatile("sti; hlt");
    }

    /* Give DHCP/ARP a moment to settle, then run the real check. */
    ota_update_info_t info;
    /* P0fix2 BUG-0037 (A5-02): line2 was 160 bytes while "Changes: "(9) +
     * info.changes (up to 255) + NUL = 265 — the server-supplied changes
     * text smashed 105 bytes of this kernel-thread stack (auto_check runs
     * on boot).  272 covers the largest field with margin.  P2D3C: the
     * zh label (MSG_UPD_CHANGES_LABEL, "更新内容：" = 15 bytes) + a
     * 255-byte zh body + NUL = 271 - still inside the 272 budget. */
    char line2[272];
    int rc = ota_update_check(&info);
    if (rc == OC_UPDATE_OK) {
        au_print("Current version is up to date.");
        strcpy(line2, l0_tr_("selfhost_update_version")); strcat(line2, info.version);
        au_print(line2);
        strcpy(line2, l0_tr_("selfhost_update_time"));    strcat(line2, info.time);
        au_print(line2);
        lib_log_info(l0_tr_("selfhost_update_autoupdate_check_complete_up_to_date"));
    } else if (rc == OC_UPDATE_NEW) {
        au_print("New version available.");
        strcpy(line2, l0_tr_("selfhost_update_version")); strcat(line2, info.version);
        au_print(line2);
        strcpy(line2, l0_tr_("selfhost_update_time"));    strcat(line2, info.time);
        au_print(line2);
        if (info.changes[0] || info.changes_zh[0]) {
            /* P2D3C (spec 4.6): zh locale prints the zh changelog with
             * the localized label; en keeps the byte-identical literal
             * (machine contract of the boot banner unchanged). */
            int zh = (disp_lang_get() == DISP_LANG_ZH);
            strcpy(line2, zh ? get_text(MSG_UPD_CHANGES_LABEL)
                             : "Changes: ");
            strcat(line2, (zh && info.changes_zh[0]) ? info.changes_zh
                                                     : info.changes);
            au_print(line2);
        }
        lib_log_info(l0_tr_("selfhost_update_autoupdate_check_complete_new_version_availa"));
    } else {
        /* record to log + console, never block or panic */
        char line[96]; char num[12];
        strcpy(line, l0_tr_("selfhost_update_autoupdate_check_failed_code"));
        u64_to_str((u64)(-rc), num);
        strcat(line, num);
        strcat(line, "): ");
        strcat(line, ota_update_check_strerror(rc));
        lib_log_info(line);
        return;
    }
}

int ota_update_check_async(void) {
    tid_t tid = core_kthread_create(ota_update_check_thread, NULL, "checkupdate",
                               TASK_PRIO_DEFAULT);
    return (int)tid;
}

/* ------------------------------------------------------------------ */
/* shell: checkupdate command                                          */
/* ------------------------------------------------------------------ */

/* checkupdate - run the update check now, print the report.
 * The verdict lines ("New version available." / "Current version is up
 * to date.") are MACHINE-CONTRACT English - the update wizard greps
 * them and tools/fix1_checkupdate_e2e.py greps "up to date" - so they
 * stay literals.  P2A-L0-I18N: the "Changes: " LABEL follows the
 * console locale (MSG_UPD_CHANGES_LABEL; the zh column is "更新内容："
 * while the en flow keeps the ASCII literal below byte-identical).
 * P2D3C (spec 4.6): in zh locale the BODY comes from the manifest's
 * bilingual description.zh (changes_zh) when present, otherwise the
 * flat changes value - the v2 bilingual changelog is wired end to end. */
int ota_cmd_checkupdate(const char *args) {
    (void)args;
    ota_update_info_t info;
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_reading_etc_opencube_conf"));
    int rc = ota_update_check(&info);
    if (rc == OC_UPDATE_OK) {
        screen_console_puts(l0_tr_("selfhost_update_current_version_is_up_to_date"));
        screen_console_puts(l0_tr_("selfhost_update_version")); screen_console_puts(info.version); screen_console_puts("\n");
        screen_console_puts(l0_tr_("selfhost_update_time"));     screen_console_puts(info.time);    screen_console_puts("\n");
        return 0;
    }
    if (rc == OC_UPDATE_NEW) {
        screen_console_puts(l0_tr_("selfhost_update_new_version_available"));
        screen_console_puts(l0_tr_("selfhost_update_version")); screen_console_puts(info.version); screen_console_puts("\n");
        screen_console_puts(l0_tr_("selfhost_update_time"));    screen_console_puts(info.time);    screen_console_puts("\n");
        /* P2A-L0-I18N: zh prints the localized label from the message
         * resource; en keeps the literal above (same bytes).  P2D3C:
         * the zh BODY is description.zh (changes_zh) when the manifest
         * carries it, else the flat changes value. */
        int zh = (disp_lang_get() == DISP_LANG_ZH);
        screen_console_puts(zh ? get_text(MSG_UPD_CHANGES_LABEL)
                               : "Changes: ");
        screen_console_puts((zh && info.changes_zh[0]) ? info.changes_zh
                                                       : info.changes);
        screen_console_puts("\n");
        return 0;
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate"));
    screen_console_puts(ota_update_check_strerror(rc));
    screen_console_puts("\n");
    return 1;
}

/* ------------------------------------------------------------------ */
/* shell: checkupdate_test                                             */
/* ------------------------------------------------------------------ */

/* Unit-level self-test of the pieces that do not depend on the network
 * (URL scheme parsing + JSON field extraction, including failure paths),
 * then one live probe using the configured ota_update_url. */
int ota_cmd_checkupdate_test(const char *args) {
    (void)args;
    int pass = 0, total = 0;
    const char *ok;

    /* 1. https:// prefix -> TLS */
    total++;
    ok = "FAIL";
    {
        ota_update_url_t u;
        if (ota_update_url_parse("https://10.0.2.2:8443/update.json", &u) == 0 &&
            u.use_tls == 1 && u.port == 8443 &&
            strcmp(u.host, "10.0.2.2") == 0 &&
            strcmp(u.path, "/update.json") == 0) { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_https_prefix_tls")); screen_console_puts(ok); screen_console_puts("\n");

    /* 2. http:// prefix -> plain HTTP */
    total++;
    ok = "FAIL";
    {
        ota_update_url_t u;
        if (ota_update_url_parse("http://10.0.2.2:8008/update.json", &u) == 0 &&
            u.use_tls == 0 && u.port == 8008) { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_http_prefix_http")); screen_console_puts(ok); screen_console_puts("\n");

    /* 3. other prefix -> rejected */
    total++;
    ok = "FAIL";
    {
        ota_update_url_t u;
        if (ota_update_url_parse("ftp://10.0.2.2/update.json", &u) == OC_UPDATE_E_PREFIX)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_ftp_prefix_rejected")); screen_console_puts(ok); screen_console_puts("\n");

    /* 4. JSON: valid manifest parses all three fields */
    total++;
    ok = "FAIL";
    {
        static const char *doc =
            "{\n  \"version\": \"WP-10\",\n  \"time\": \"2026-10-15\","
            "\n  \"changes\": \"driver optimization + config file\"\n}\n";
        char v[32], t[32], c[128];
        if (ota_update_json_string(doc, "version", v, sizeof(v)) == 0 &&
            strcmp(v, "WP-10") == 0 &&
            ota_update_json_string(doc, "time", t, sizeof(t)) == 0 &&
            strcmp(t, "2026-10-15") == 0 &&
            ota_update_json_string(doc, "changes", c, sizeof(c)) == 0 &&
            strcmp(c, "driver optimization + config file") == 0)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_json_manifest_parses")); screen_console_puts(ok); screen_console_puts("\n");

    /* 5. JSON: broken manifest is rejected */
    total++;
    ok = "FAIL";
    {
        static const char *bad = "this is not json at all";
        char v[32];
        if (ota_update_json_string(bad, "version", v, sizeof(v)) != 0)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_broken_json_rejected")); screen_console_puts(ok); screen_console_puts("\n");

    /* 6. 300-byte changes value parses into a 1 KiB buffer (the heap
     * truncation path of ota_update_check relies on this) */
    total++;
    ok = "FAIL";
    {
        char doc[512];
        char big[301];
        for (int i = 0; i < 300; i++) big[i] = 'a';
        big[300] = 0;
        strcpy(doc, l0_tr_("selfhost_update_version_v_time_t_changes"));
        strcat(doc, big);
        strcat(doc, "\"}");
        char c[1024];
        if (ota_update_json_string(doc, "changes", c, sizeof(c)) == 0 &&
            (int)strlen(c) == 300) { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_byte_changes_parses_into_ki")); screen_console_puts(ok); screen_console_puts("\n");

    /* 7. the old 128-byte buffer rejects a 300-byte value with -8 --
     * the exact failure mode that broke checkupdate against the WP-10a
     * manifest (174-byte changes) and motivated the truncation fix */
    total++;
    ok = "FAIL";
    {
        char doc[512];
        char big[301];
        for (int i = 0; i < 300; i++) big[i] = 'a';
        big[300] = 0;
        strcpy(doc, l0_tr_("selfhost_update_version_v_time_t_changes"));
        strcat(doc, big);
        strcat(doc, "\"}");
        char c[128];
        if (ota_update_json_string(doc, "changes", c, sizeof(c)) == -8)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_byte_changes_rejected_by_by")); screen_console_puts(ok); screen_console_puts("\n");

    /* 8. Plan D: changes_v2_url extracts from a manifest that carries it
     * (the field the server adds so new kernels can upgrade to the long
     * changelog while old kernels keep reading the short one) */
    total++;
    ok = "FAIL";
    {
        static const char *doc =
            "{\"version\":\"V\",\"time\":\"T\","
            "\"changes\":\"short\","
            "\"changes_v2_url\":\"https://host.example/OpenCubeOS/update-v2.json\"}";
        char u[192];
        if (ota_update_changes_v2_url(doc, u, (int)sizeof(u)) == 0 &&
            strcmp(u, "https://host.example/OpenCubeOS/update-v2.json") == 0)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_changes_v_url_extracts_from")); screen_console_puts(ok); screen_console_puts("\n");

    /* 9. Plan D failure paths: a manifest without changes_v2_url yields
     * -1, and ota_update_fetch_changes_v2 rejects non-absolute URLs
     * without touching the output buffer (no network access needed) */
    total++;
    ok = "FAIL";
    {
        static const char *doc =
            "{\"version\":\"V\",\"time\":\"T\",\"changes\":\"short\"}";
        char u[192];
        char out[64];
        strcpy(out, "keep");
        if (ota_update_changes_v2_url(doc, u, (int)sizeof(u)) == -1 &&
            ota_update_fetch_changes_v2("ftp://host.example/v2.json",
                                       out, (int)sizeof(out)) == -1 &&
            strcmp(out, "keep") == 0 &&
            ota_update_fetch_changes_v2("notaurl", out, (int)sizeof(out)) == -1 &&
            strcmp(out, "keep") == 0)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_changes_v_missing_rejected")); screen_console_puts(ok); screen_console_puts("\n");

    /* 10. v2 field names: the canonical "changes" is picked from a v2
     * body, and the WP-10d spelling "changes_full" is accepted too
     * (both names stay parseable; "changes" wins when both appear) */
    total++;
    ok = "FAIL";
    {
        static const char *doc_c =
            "{\"version\":\"V\",\"changes\":\"long-canonical\"}";
        static const char *doc_cf =
            "{\"version\":\"V\",\"changes_full\":\"long-full-name\"}";
        static const char *doc_both =
            "{\"changes\":\"short-wins\",\"changes_full\":\"ignored\"}";
        static const char *doc_none =
            "{\"version\":\"V\",\"time\":\"T\"}";
        char v[64];
        if (v2_pick_changes(doc_c, v, (int)sizeof(v)) == 0 &&
            strcmp(v, "long-canonical") == 0 &&
            v2_pick_changes(doc_cf, v, (int)sizeof(v)) == 0 &&
            strcmp(v, "long-full-name") == 0 &&
            v2_pick_changes(doc_both, v, (int)sizeof(v)) == 0 &&
            strcmp(v, "short-wins") == 0 &&
            v2_pick_changes(doc_none, v, (int)sizeof(v)) == -1)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_v_long_changelog_accepts_ch")); screen_console_puts(ok); screen_console_puts("\n");

    /* 11. a v2 body whose long changelog exceeds the 1024-byte parse
     * buffer reports -8 (value too large) instead of silently picking
     * the other name or returning garbage */
    total++;
    ok = "FAIL";
    {
        char *doc = (char *)kmalloc(2048);
        if (doc) {
            strcpy(doc, l0_tr_("selfhost_update_changes_full"));
            for (int i = 0; i < 1100; i++) strcat(doc, "x");
            strcat(doc, "\"}");
            char v[64];
            if (v2_pick_changes(doc, v, (int)sizeof(v)) == -8)
                { ok = "PASS"; pass++; }
            kfree(doc);
        }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_oversized_v_changelog_repor")); screen_console_puts(ok); screen_console_puts("\n");

    /* 12. git-describe descendant helper (BUG-0347 stage 3), fixed inputs
     * so the shape rules are pinned regardless of the build-time version */
    total++;
    ok = "FAIL";
    if (ota_update_describe_descendant("WP-X-3-gdeadbee", "WP-X") == 1 &&
        ota_update_describe_descendant("WP-X-12-g0abc123", "WP-X") == 1 &&
        ota_update_describe_descendant("WP-Y-3-gdeadbee", "WP-X") == 0 &&
        ota_update_describe_descendant("WP-X", "WP-X") == 0 &&
        ota_update_describe_descendant("WP-X-gdeadbee", "WP-X") == 0 &&
        ota_update_describe_descendant("WP-X-3-gdeadbe", "WP-X") == 0 &&
        ota_update_describe_descendant("WP-X-3-gDEADBEE", "WP-X") == 0 &&
        ota_update_describe_descendant("WP-XY-3-gdeadbee", "WP-X") == 0)
        { ok = "PASS"; pass++; }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_describe_descendant_shapes")); screen_console_puts(ok); screen_console_puts("\n");

    /* 13. numeric build-id gate (stage 1): server build > local -> newer;
     * server build <= local -> current.  Both sides must be non-zero for
     * the numeric path to engage (OC_KERNEL_BUILD is baked in by the
     * Makefile as rev-list count, so it is always > 0 in a real build). */
    total++;
    ok = "FAIL";
    if ((u64)OC_KERNEL_BUILD > 0 &&
        ota_update_remote_is_newer("whatever-tag", (u64)OC_KERNEL_BUILD) == 0 &&
        ota_update_remote_is_newer("whatever-tag", (u64)OC_KERNEL_BUILD + 1) == 1 &&
        ota_update_remote_is_newer("whatever-tag", 0) == 1)
        { ok = "PASS"; pass++; }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_numeric_build_id_compare")); screen_console_puts(ok); screen_console_puts("\n");

    /* 14. P2D3C (spec 4.6): the bilingual description object -
     * ota_update_json_desc extracts the per-language member from the
     * one-level-nested object, and the absence paths (-1) stay silent.
     * Locale-independent: the lang is an explicit argument, so this
     * pins the parser for both en and zh regardless of the console. */
    total++;
    ok = "FAIL";
    {
        static const char *doc =
            "{\"version\":\"V\",\"time\":\"T\",\"changes\":\"one-liner\","
            "\"description\":{\"en\":\"full english text\","
            "\"zh\":\"运行时加固：修复\"}}";
        char e[64], z[64];
        if (ota_update_json_desc(doc, "en", e, (int)sizeof(e)) == 0 &&
            strcmp(e, "full english text") == 0 &&
            ota_update_json_desc(doc, "zh", z, (int)sizeof(z)) == 0 &&
            strcmp(z, "运行时加固：修复") == 0 &&
            ota_update_json_desc(doc, "fr", z, (int)sizeof(z)) == -1)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_description_en_zh_extracts")); screen_console_puts(ok); screen_console_puts("\n");

    /* 15. P2D3C: a manifest WITHOUT the description object leaves the
     * zh member unfound (-1) - the zh display then falls back to the
     * flat changes value (never a check failure) */
    total++;
    ok = "FAIL";
    {
        static const char *doc =
            "{\"version\":\"V\",\"time\":\"T\",\"changes\":\"short\"}";
        char z[64];
        strcpy(z, "keep");
        if (ota_update_json_desc(doc, "zh", z, (int)sizeof(z)) == -1 &&
            strcmp(z, "keep") == 0)
            { ok = "PASS"; pass++; }
    }
    screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_missing_description_keeps_f")); screen_console_puts(ok); screen_console_puts("\n");

    /* 16. live probe with the configured ota_update_url (HTTP or HTTPS) */
    total++;
    {
        ota_update_info_t info;
        int rc = ota_update_check(&info);
        ok = (rc == OC_UPDATE_OK || rc == OC_UPDATE_NEW) ? "PASS" : "FAIL";
        if (rc == OC_UPDATE_OK || rc == OC_UPDATE_NEW) pass++;
        screen_console_puts(l0_tr_("selfhost_update_checkupdate_test_live_probe"));
        screen_console_puts(ota_update_check_strerror(rc));
        screen_console_puts("): ");
        screen_console_puts(ok);
        screen_console_puts("\n");
    }

    char line[64]; char num[12];
    strcpy(line, l0_tr_("selfhost_update_checkupdate_test"));
    u64_to_str((u64)pass, num); strcat(line, num);
    strcat(line, "/");
    u64_to_str((u64)total, num); strcat(line, num);
    strcat(line, pass == total ? " PASS" : " FAIL");
    screen_console_puts(line);
    screen_console_puts("\n");
    return (pass == total) ? 0 : 1;
}

/* ------------------------------------------------------------------ */
/* L1 extension surface (kernel/ext.h)                                 */
/* ------------------------------------------------------------------ */

int l1_ext_check_update(l1_ext_update_info_t *out) {
    ota_update_info_t info;
    int rc = ota_update_check(&info);
    if (out) {
        for (int i = 0; i < (int)sizeof(out->version); i++)
            out->version[i] = info.version[i];
        for (int i = 0; i < (int)sizeof(out->time); i++)
            out->time[i] = info.time[i];
        for (int i = 0; i < (int)sizeof(out->changes); i++)
            out->changes[i] = info.changes[i];
        /* P2D3C (spec 4.6): the zh changelog rides the same L1 surface
         * (l1_ext_update_info_t mirrors ota_update_info_t). */
        for (int i = 0; i < (int)sizeof(out->changes_zh); i++)
            out->changes_zh[i] = info.changes_zh[i];
    }
    return rc;
}

int l1_ext_check_update_async(void) {
    return ota_update_check_async();
}
