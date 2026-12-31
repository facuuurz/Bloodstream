#!/usr/bin/env python3
"""A local RTMP server for tests: every connection that publishes becomes OUT-1.flv, OUT-2.flv and so on.

usage: rtmpsink.py PORT OUT [--drop SECONDS] [--reject] [--hangup]
  --drop      cuts the first connection after that many seconds of video, as a failing network does
  --reject    refuses every stream with a reason that repeats the stream key, as some servers do
  --hangup    closes the connection when a stream is published, without a word, as Twitch does with a wrong key
Only this machine can connect. It ends when it is killed.
"""
import socket, struct, sys

port, base, args = int(sys.argv[1]), sys.argv[2], sys.argv[3:]
drop = float(args[args.index("--drop") + 1]) if "--drop" in args else 0


def amf(*values):
    out = b""
    for v in values:
        if v is None: out += b"\x05"
        elif isinstance(v, (int, float)): out += b"\x00" + struct.pack(">d", v)
        elif isinstance(v, str): out += b"\x02" + struct.pack(">H", len(v)) + v.encode()
        else: out += b"\x03" + b"".join(struct.pack(">H", len(k)) + k.encode() + amf(x) for k, x in v.items()) + b"\x00\x00\x09"
    return out


def strings(body):  # every short AMF string of a command, enough to read its name and the stream key
    out, at = [], 0
    while at < len(body):
        if body[at] == 2: n = struct.unpack(">H", body[at + 1:at + 3])[0]; out.append(body[at + 3:at + 3 + n].decode(errors="replace")); at += 3 + n
        elif body[at] == 0: at += 9
        elif body[at] == 5: at += 1
        else: break
    return out


class Peer:
    def __init__(self, s): self.s, self.buf = s, b""
    def read(self, n):
        while len(self.buf) < n:
            got = self.s.recv(65536)
            if not got: raise EOFError
            self.buf += got
        out, self.buf = self.buf[:n], self.buf[n:]
        return out
    def send(self, kind, body, stream=0):
        self.s.sendall(b"\x03\x00\x00\x00" + struct.pack(">I", len(body))[1:] + bytes([kind]) + struct.pack("<I", stream) + b"\xc3".join(body[i:i + 128] for i in range(0, len(body), 128)))


def serve(p, path):
    p.read(1537); p.s.sendall(b"\x03" + bytes(1536) + bytes(1536)); p.read(1536)
    size, chans, flv, first = 128, {}, None, None
    while True:
        head = p.read(1)[0]; form, cs = head >> 6, head & 63
        c = chans.setdefault(cs, {"ts": 0, "len": 0, "kind": 0, "data": b"", "delta": 0, "ext": False})
        if form < 3:
            t = int.from_bytes(p.read(3), "big")
            if form < 2: c["len"] = int.from_bytes(p.read(3), "big"); c["kind"] = p.read(1)[0]
            if form == 0: p.read(4)
            c["ext"] = t == 0xffffff
            if c["ext"]: t = int.from_bytes(p.read(4), "big")
            c["ts"] = t if form == 0 else c["ts"] + t
        elif c["ext"]: p.read(4)
        c["data"] += p.read(min(size, c["len"] - len(c["data"])))
        if len(c["data"]) < c["len"]: continue
        kind, body, c["data"] = c["kind"], c["data"], b""
        if kind == 1: size = struct.unpack(">I", body)[0]
        elif kind == 20:
            words = strings(body); name = words[0]
            if name == "connect": p.send(20, amf("_result", 1, {"fmsVer": "FMS/3,0,1,123"}, {"level": "status", "code": "NetConnection.Connect.Success", "description": "ok"}))
            elif name == "createStream": p.send(20, amf("_result", 4, None, 1))
            elif name == "publish":
                if "--hangup" in args: return "hung up"
                if "--reject" in args:
                    p.send(20, amf("onStatus", 0, None, {"level": "error", "code": "NetStream.Publish.BadName", "description": f"stream {words[1]} is not allowed"}), 1)
                    return "rejected"
                p.send(20, amf("onStatus", 0, None, {"level": "status", "code": "NetStream.Publish.Start", "description": "go"}), 1)
                flv = open(path, "wb"); flv.write(b"FLV\x01\x05\x00\x00\x00\x09" + bytes(4))
        elif kind in (8, 9) and flv:
            flv.write(bytes([kind]) + struct.pack(">I", len(body))[1:] + struct.pack(">I", c["ts"])[1:] + bytes([c["ts"] >> 24]) + bytes(3) + body + struct.pack(">I", len(body) + 11)); flv.flush()
            if kind == 9 and drop and path.endswith("-1.flv") and c["ts"] > drop * 1000: return "dropped on purpose"


srv = socket.create_server(("127.0.0.1", port)); n = 0
while True:
    s, _ = srv.accept(); n += 1
    try: why = serve(Peer(s), f"{base}-{n}.flv")
    except (EOFError, OSError) as e: why = f"ended ({type(e).__name__})"
    s.close(); print(f"connection {n}: {why}", flush=True)
