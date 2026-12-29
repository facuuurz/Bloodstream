#!/usr/bin/env python3
"""TLS front for a local RTMP server, for testing RTMPS: proxy.py CERT KEY LISTEN_PORT TARGET_PORT"""
import socket, ssl, sys, threading
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(sys.argv[1], sys.argv[2])
srv = socket.create_server(("127.0.0.1", int(sys.argv[3])))
def pump(a, b):
    try:
        while data := a.recv(65536): b.sendall(data)
    except OSError: pass
    for s in (a, b):
        try: s.shutdown(socket.SHUT_RDWR)
        except OSError: pass
while True:
    raw, _ = srv.accept()
    try: tls = ctx.wrap_socket(raw, server_side=True)
    except (ssl.SSLError, OSError) as e: print("refused by client:", e, flush=True); continue
    up = socket.create_connection(("127.0.0.1", int(sys.argv[4])))
    for pair in ((tls, up), (up, tls)): threading.Thread(target=pump, args=pair, daemon=True).start()
