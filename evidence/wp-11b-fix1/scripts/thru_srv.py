#!/usr/bin/env python3
"""Host-side peer (third-party witness) for the Open Cube OS `nic_thru` test.

The guest test (L1SVC_NET_NIC_THRU, ocos/services/net/src/svc_net_core.c,
nic_thru_open) connects, sends ONE 8-byte request and then only reads:

    'O' 'C' 'T' 'H'  seed_lo seed_hi  mib_lo mib_hi      (both LE u16)

The peer streams `mib` MiB of the deterministic pattern the guest verifies
byte by byte:

    byte(k) = (j * 7 + 13 + seed * 31) & 0xFF,  j = k & 0xFF   (period 256)

and writes one log line per connection:

    serve <peer> seed=<n> mib=<n> sent=<bytes> complete|broken

`sent` is the number of bytes handed to the socket before the guest closed
the connection; `complete` means the whole pattern went out.  The guest's
"rx=... corrupt=... PASS" line must be read against this log: a guest that
claims more bytes than the peer sent is a false green (the WP-11a report
section 9.4 explains why this witness exists).

Usage:  thru_srv.py <port> [host]        (host default 127.0.0.1; QEMU user
mode networking reaches the host loopback as 10.0.2.2 from the guest)
Stop:   Ctrl-C, or `kill` - the listener exits when stdin sees EOF.
"""
import socket
import struct
import sys
import threading
import time

PAT = {}
total_lock = threading.Lock()
TOTAL = {"conn": 0, "bytes": 0}


def pattern(seed):
    t = PAT.get(seed)
    if t is None:
        t = bytes(((j * 7 + 13 + seed * 31) & 0xFF) for j in range(256))
        PAT[seed] = t
    return t


def log(msg):
    sys.stdout.write(time.strftime("[%H:%M:%S] ") + msg + "\n")
    sys.stdout.flush()


def serve(conn, addr):
    try:
        conn.settimeout(120)
        req = b""
        while len(req) < 8:
            d = conn.recv(8 - len(req))
            if not d:
                log("serve %s closed before the request (%d bytes)" % (addr[0], len(req)))
                return
            req += d
        if req[:4] != b"OCTH":
            log("serve %s BAD REQUEST %r" % (addr[0], req))
            return
        seed, mib = struct.unpack("<HH", req[4:8])
        chunk = pattern(seed) * 64                     # 16 KiB
        want = mib * 1024 * 1024
        sent = 0
        broken = False
        while sent < want:
            n = min(len(chunk), want - sent)
            try:
                conn.sendall(chunk[:n])
            except (BrokenPipeError, ConnectionResetError, OSError):
                broken = True
                break
            sent += n
        status = "broken" if (broken or sent != want) else "complete"
        log("serve %s seed=%d mib=%d sent=%d %s" % (addr[0], seed, mib, sent, status))
        with total_lock:
            TOTAL["conn"] += 1
            TOTAL["bytes"] += sent
        # let the guest read to EOF
        try:
            conn.shutdown(socket.SHUT_WR)
            conn.settimeout(5)
            while conn.recv(4096):
                pass
        except OSError:
            pass
    except socket.timeout:
        log("serve %s timeout" % (addr[0],))
    except Exception as e:                              # witness never dies silently
        log("serve %s error %r" % (addr[0], e))
    finally:
        conn.close()


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8901
    host = sys.argv[2] if len(sys.argv) > 2 else "127.0.0.1"
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((host, port))
    srv.listen(8)
    log("thru_srv listening on %s:%d" % (host, port))
    try:
        while True:
            conn, addr = srv.accept()
            log("accept from %s:%d" % addr)
            threading.Thread(target=serve, args=(conn, addr), daemon=True).start()
    except KeyboardInterrupt:
        pass
    finally:
        log("thru_srv served %d connection(s), %d bytes" % (TOTAL["conn"], TOTAL["bytes"]))
        srv.close()


if __name__ == "__main__":
    main()
