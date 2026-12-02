#!/usr/bin/env python3
"""
Tiny stand-in for the game's host so you can test bot_player.py WITHOUT the game.
    terminal 1:  python3 mock_host.py
    terminal 2:  python3 bot_player.py          (try  --die 6 --revive 3 )
It speaks just enough of the protocol: welcome, roster, lan_init, state snapshots with ghost pipes,
a rain event, a 20 s timer, then game over.  Press Ctrl+C to stop.
"""
import json, random, socket, threading, time

PORT = 45454
srv = socket.socket()
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("0.0.0.0", PORT))
srv.listen(1)
print("mock host listening on port %d - start bot_player.py now" % PORT)
conn, addr = srv.accept()
print("bot connected from", addr)
lock = threading.Lock()


def send(o):
    with lock:
        conn.sendall((json.dumps(o) + "\n").encode())


def reader():
    buf = b""
    while True:
        d = conn.recv(65536)
        if not d:
            print("bot left"); import os; os._exit(0)
        buf += d
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            if not line.strip():
                continue
            m = json.loads(line)
            if m.get("type") in ("profile", "emote", "rematch_req"):
                print("host got:", m)
            if m.get("type") == "profile":
                name = m.get("name", "")
                if name == "ZIPPY WREN":      # pretend the host is called that too -> force a rename
                    send({"type": "rename", "name": "SLEEPY KIWI"})
                    name = "SLEEPY KIWI"
                send({"type": "roster", "p": [{"n": "ZIPPY WREN"}, {"n": name}]})


threading.Thread(target=reader, daemon=True).start()
send({"type": "welcome", "playerId": 1})
time.sleep(1.5)
send({"type": "lan_init", "cfg": {"gravity": 560, "flapStrength": 200, "winRule": 2, "weather": 2, "fakePipes": 1}})
time.sleep(3.2)                                   # the bot starts flying 3 s after lan_init
t0 = time.time()
pipes, nid, nextx = [], 1, 330.0
last = time.time()
sent_wx = False
while True:
    time.sleep(1 / 30)
    now = time.time(); dt = now - last; last = now
    el = now - t0
    for p in pipes:
        p[1] -= 120.0 * dt
    pipes = [p for p in pipes if p[1] > -60]
    if not pipes or pipes[-1][1] < nextx - 170:
        pipes.append([nid, 330.0, random.uniform(75, 150), 1 if nid % 4 == 0 else 0]); nid += 1
    if el > 4 and not sent_wx:
        sent_wx = True
        send({"type": "wx", "k": 1, "d": 1, "n": 8.0})
    flat = [round(v, 1) if isinstance(v, float) else v for p in pipes for v in p]
    over = el > 20
    send({"type": "state", "ph": 3 if over else 2, "p": flat, "tm": max(0.0, 20 - el), "w": 1 if over else -2})
    if over:
        print("sent game over; leaving the connection open for 6 s")
        time.sleep(6)
        break
