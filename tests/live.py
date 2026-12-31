# live.py show | load | set k=v ... | unload | perf SECONDS     (Master FX position 4, through Schwung's own web interface)
import socket, os, base64, json, struct, sys, time
POS = "fx4"; SO = "/data/UserData/schwung/modules/audio_fx/genloss/genloss.so"
class WS:
    def __init__(s):
        s.s = socket.create_connection(("127.0.0.1", 7700), 5); k = base64.b64encode(os.urandom(16)).decode()
        s.s.sendall(("GET /ws/remote-ui HTTP/1.1\r\nHost: 127.0.0.1:7700\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n" % k).encode())
        b = b""
        while b"\r\n\r\n" not in b:
            x = s.s.recv(1)
            if not x: break
            b += x
        if b" 101 " not in b.split(b"\r\n")[0]: sys.exit("refused: " + b.decode()[:300])
    def send(s, o):
        d = json.dumps(o).encode(); m = os.urandom(4); n = len(d)
        h = b"\x81" + (bytes([128 | n]) if n < 126 else b"\xfe" + struct.pack(">H", n))
        s.s.sendall(h + m + bytes(c ^ m[i & 3] for i, c in enumerate(d)))
    def need(s, n):
        b = b""
        while len(b) < n:
            x = s.s.recv(n - len(b))
            if not x: raise EOFError
            b += x
        return b
    def msgs(s, secs):
        end = time.time() + secs; out = []; part = b""
        while time.time() < end:
            s.s.settimeout(max(0.05, end - time.time()))
            try: h = s.need(2)
            except (socket.timeout, EOFError): break
            s.s.settimeout(5); n = h[1] & 127
            if n == 126: n = struct.unpack(">H", s.need(2))[0]
            elif n == 127: n = struct.unpack(">Q", s.need(8))[0]
            part += s.need(n)
            if h[0] & 128:
                if (h[0] & 15) in (0, 1):
                    try: out.append(json.loads(part))
                    except ValueError: pass
                part = b""
        return out
def snap():
    for _ in range(200):
        b = open("/dev/shm/schwung-perf", "rb").read(); h = struct.unpack_from("<6I", b)
        if h[0] == 0x50455246 and not h[2] & 1 and struct.unpack_from("<I", open("/dev/shm/schwung-perf", "rb").read(), 8)[0] == h[2]: break
        time.sleep(0.003)
    q = struct.unpack_from("<101Q", b, 24); return h, q, struct.unpack_from("<4I", b, 832)
def perf(secs):
    rows = []; end = time.time() + secs; last = None; h, q, u = snap(); o0 = u[3]
    while time.time() < end:
        h, q, u = snap()
        if q != last: rows.append(q); last = q
        time.sleep(0.5)
    n = len(rows); av = lambda i: sum(r[i] for r in rows) / n; mx = lambda i: max(r[i] for r in rows)
    print("version %d window %d frames, %d readings; period %d us" % (h[1], h[5], n, q[0]))
    print("  before-transfer work avg %.0f max %d | after avg %.0f max %d | transfer and wait avg %.0f" % (av(3), mx(4), av(7), mx(8), av(5)))
    for s in range(4): print("  slot %d: synth avg %.0f max %d | fx avg %.0f max %d" % (s + 1, av(65 + s), mx(69 + s), av(73 + s), mx(77 + s)))
    print("  master fx avg", [round(av(81 + i)) for i in range(8)], "max", [mx(89 + i) for i in range(8)])
    print("  overruns during this reading: %d (total %d)" % (u[3] - o0, u[3]))
def show():
    w = WS(); w.send({"type": "subscribe_master_fx"})
    for m in w.msgs(4):
        t = m.get("type"); s = json.dumps(m)
        print(t, len(s), s[:700] if t in ("master_fx_info", "error") or "param" in t and "chain" not in t else s[:160])
c = sys.argv[1]
if c == "perf": perf(float(sys.argv[2]))
elif c == "show": show()
else:
    w = WS(); pre = "master_fx:%s:" % POS
    todo = [("module", SO)] if c == "load" else [("module", "")] if c == "unload" else [a.split("=", 1) for a in sys.argv[2:]]
    for k, v in todo:
        w.send({"type": "set_master_fx_param", "key": pre + k, "value": v}); time.sleep(0.05)
    for m in w.msgs(1.0):
        if m.get("type") == "error": print("ERROR", m)
