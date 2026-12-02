#!/usr/bin/env python3
"""
Fake extra player for testing LAN multiplayer (Flappy Bird, v2.6).

HOW TO RUN IT
-------------
A) ONE emulator + your Mac/PC (easiest):
     1. In the emulator:  LAN > CREATE TEAM   (stay on that screen)
     2. In a terminal:    adb forward tcp:45454 tcp:45454
                          python3 bot_player.py
     3. The bot appears as a seat in the cinema lobby. Press START MATCH.

B) A REAL phone as host (same Wi-Fi as your computer):
     1. On the phone:     LAN > CREATE TEAM, read the IP shown under the team code
     2. On the computer:  python3 bot_player.py --host 192.168.1.23

C) NO game at all (just to check the bot itself works):
     terminal 1:  python3 mock_host.py
     terminal 2:  python3 bot_player.py

Needs only Python 3.8+, no extra packages.

WHAT THE BOT DOES
-----------------
  * joins with the profile name you give it (--name), flies its own bird through the pipes,
  * understands rain (heavier bird -> more gravity), ghost pipes, the match timer and renames,
  * after --die seconds it "dies" and spectates, sending random emoji,
  * with --revive N it comes back N seconds after dying (tests revive sync, no gems needed),
  * when the match is over it asks YOU for a rematch; if YOU press REMATCH it accepts after 1.5 s.

TESTING IDEAS
  python3 bot_player.py --name "ZIPPY WREN"   # same name as the host -> host gives the bot a new unique name
  python3 bot_player.py --die 0                 # never dies: test SCORE / TIMED rules
  python3 bot_player.py --die 8 --revive 3      # dies at 8 s, revives at 11 s
  python3 bot_player.py --decline               # answers NO to your rematch requests

OPTIONS
  --host IP     host address                                   [127.0.0.1]
  --port N      port                                           [45454]
  --name TEXT   profile name (max 10 chars)                    [BOT PIGEON]
  --skin N / --hat N   which bird it uses                      [2 / 0]
  --die N       seconds of flying before the bot dies (0=never) [10]
  --revive N    seconds after dying until it revives (0=never)  [0]
  --emoji N     seconds between emoji while spectating          [2.0]
  --no-ask      do not ask for a rematch by itself
  --decline     answer NO to your rematch requests
  --quiet       print less
"""
import argparse, json, random, socket, sys, threading, time

ap = argparse.ArgumentParser(description="Fake second player for LAN testing")
ap.add_argument("--host", default="127.0.0.1")
ap.add_argument("--port", type=int, default=45454)
ap.add_argument("--name", default="BOT PIGEON")
ap.add_argument("--skin", type=int, default=2)
ap.add_argument("--hat", type=int, default=0)
ap.add_argument("--die", type=float, default=10.0)
ap.add_argument("--revive", type=float, default=0.0)
ap.add_argument("--emoji", type=float, default=2.0)
ap.add_argument("--no-ask", action="store_true")
ap.add_argument("--decline", action="store_true")
ap.add_argument("--quiet", action="store_true")
args = ap.parse_args()

GROUND_Y, BIRD_X, PIPE_W = 230.0, 96.0, 44.0
FAKE_TRIGGER = 84.0
EMOJI = ["LOL", "WOW", "COOL", "MAD", "LOVE"]
WEATHER = ["CLEAR", "RAIN", "WIND", "STORM"]
RULES = ["SCORE", "SURVIVOR", "TIMED"]


def log(*a):
    print(*a, flush=True)


def vlog(*a):
    if not args.quiet:
        print(*a, flush=True)


try:
    sock = socket.create_connection((args.host, args.port), timeout=5)
except OSError as e:
    log("Could not connect to %s:%d (%s)." % (args.host, args.port, e))
    log("  - Is the game on LAN > CREATE TEAM?  - Emulator: did you run  adb forward tcp:%d tcp:%d ?" % (args.port, args.port))
    log("  - Real phone: use --host <phone ip>   - No game: run mock_host.py first")
    sys.exit(1)
sock.settimeout(None)
lock = threading.Lock()


def send(obj):
    with lock:
        sock.sendall((json.dumps(obj) + "\n").encode())


st = dict(id=1, name=args.name.upper()[:10], in_match=False, match_t=0.0, dead=False, dead_at=0.0, revived=False,
          y=112.0, vy=0.0, fl=0, score=0, g=560.0, flap=200.0, pipes=[], passed=set(), over=False,
          rm_active=False, asked=False, last_emoji=0.0, inv=0.0,
          wx_kind=0, wx_left=0.0, rain_i=0.0, rain_t=0.0, time_left=None, rule=0, fakes_seen=0)


def reset_match(c):
    st.update(g=c.get("gravity", 560.0), flap=c.get("flapStrength", 200.0), y=112.0, vy=0.0, fl=0,
              score=0, passed=set(), over=False, dead=False, revived=False, match_t=0.0, rm_active=False,
              asked=False, in_match=False, pipes=[], last_emoji=0.0, inv=0.0,
              wx_kind=0, wx_left=0.0, rain_i=0.0, rain_t=0.0, time_left=None, fakes_seen=0,
              rule=c.get("winRule", 0))
    vlog("rules: win rule=%s  weather=%s  fake pipes=%s  match type=%s" % (
        RULES[st["rule"] % 3], ["OFF", "NORMAL", "STORMY"][c.get("weather", 1) % 3],
        "ON" if c.get("fakePipes", 1) else "OFF", "CO-OP" if c.get("mpMatchType", 0) else "VERSUS"))


def sim_loop():
    last = time.time()
    tick = 0
    while True:
        time.sleep(1 / 60)
        now = time.time()
        dt = now - last
        last = now
        tick += 1
        if tick % 60 == 0:
            send({"type": "ping"})
        if st["over"] and not st["asked"] and not args.no_ask and not st["rm_active"] \
                and now - st.get("over_at", now) > 2.5:
            st["asked"] = True
            st["rm_active"] = True
            log("asking you for a rematch...")
            send({"type": "rematch_req"})
        if not st["in_match"] or st["over"]:
            continue
        st["match_t"] += dt
        # weather: rain makes the bird heavier (gravity +24 % at full strength), eased like the game does
        if st["wx_left"] > 0:
            st["wx_left"] -= dt
            if st["wx_left"] <= 0:
                st["wx_kind"] = 0
                st["rain_t"] = 0.0
        st["rain_i"] += max(-dt * 0.9, min(dt * 0.7, st["rain_t"] - st["rain_i"]))
        gmul = 1.0 + 0.24 * st["rain_i"]
        if st["inv"] > 0:
            st["inv"] = max(0.0, st["inv"] - dt)
        if not st["dead"] and args.die > 0 and st["match_t"] >= args.die and not st["revived"]:
            st["dead"] = True
            st["dead_at"] = now
            log("bot died -> now spectating and sending emoji")
        if st["dead"] and args.revive > 0 and not st["revived"] and now - st["dead_at"] >= args.revive:
            gy = 112.0
            for pid, x, gap_y, fake in st["pipes"]:
                if x + PIPE_W > BIRD_X - 6:
                    gy = gap_y
                    break
            st.update(dead=False, revived=True, y=gy, vy=0.0, inv=2.6)
            log("bot REVIVED at y=%.0f (2.6 s shield)" % gy)
        if st["dead"]:
            if now - st["last_emoji"] >= args.emoji:
                st["last_emoji"] = now
                e = random.randint(0, 4)
                log("emoji", EMOJI[e])
                send({"type": "emote", "id": st["id"], "e": str(e)})
        else:
            target = 120.0
            for pid, x, gap_y, fake in st["pipes"]:
                if x + PIPE_W > BIRD_X - 6:
                    target = gap_y + 8
                    break
            if st["y"] > target and st["vy"] > -20:
                st["vy"] = -st["flap"]
                st["fl"] += 1
            st["vy"] = min(400.0, st["vy"] + st["g"] * gmul * dt)
            st["y"] = max(8.0, min(GROUND_Y - 10, st["y"] + st["vy"] * dt))
            for pid, x, gap_y, fake in st["pipes"]:
                if x + PIPE_W / 2 < BIRD_X and pid not in st["passed"]:
                    st["passed"].add(pid)
                    st["score"] += 1
        if tick % 2 == 0:
            send({"type": "bird", "y": round(st["y"], 1), "vy": round(st["vy"], 1),
                  "a": round(max(-28, min(70, st["vy"] * 0.16)), 1), "sc": st["score"], "co": st["score"] // 3,
                  "lv": 0 if st["dead"] else 3, "al": 0 if st["dead"] else 1,
                  "inv": round(st["inv"], 2), "fl": st["fl"]})


threading.Thread(target=sim_loop, daemon=True).start()
log("connected to %s:%d, waiting for the host..." % (args.host, args.port))
buf = b""
while True:
    chunk = sock.recv(65536)
    if not chunk:
        log("host closed the connection")
        sys.exit(0)
    buf += chunk
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        if not line.strip():
            continue
        m = json.loads(line)
        t = m.get("type")
        if t == "welcome":
            st["id"] = m.get("playerId", 1)
            log("joined as player", st["id"] + 1)
            send({"type": "hello", "protocol": 3})
            send({"type": "profile", "skin": args.skin, "hat": args.hat, "name": st["name"], "ww": 480})
        elif t == "rename":
            st["name"] = m.get("name", st["name"])
            log("the host says that name was taken -> you are now:", st["name"])
        elif t == "lan_init":
            reset_match(m.get("cfg", {}))
            log("match starting...")
            threading.Timer(3.0, lambda: st.update(in_match=True, vy=-140.0)).start()
        elif t == "wx":
            k = int(m.get("k", 0))
            st["wx_kind"] = k
            st["wx_left"] = float(m.get("n", 12.0))
            st["rain_t"] = {1: 0.85, 3: 1.0}.get(k, 0.0)
            vlog("weather:", WEATHER[k % 4], "direction", m.get("d"), "for %.0fs" % st["wx_left"])
        elif t == "bolt":
            vlog("lightning at x=%.2f" % m.get("x", 0.5))
        elif t == "state":
            p = m.get("p", [])
            # pipes come as 4 numbers each: id, x, gapY, ghost flag (1 = fake pipe)
            st["pipes"] = [(p[i], p[i + 1], p[i + 2], p[i + 3]) for i in range(0, len(p) - 3, 4)]
            fk = sum(1 for q in st["pipes"] if q[3] == 1)
            if fk > st["fakes_seen"]:
                st["fakes_seen"] = fk
                vlog("ghost pipe on the way (%d on screen)" % fk)
            if "tm" in m:
                st["time_left"] = m["tm"]
            if m.get("ph") == 3 and not st["over"]:
                st["over"] = True
                st["over_at"] = time.time()
                w = m.get("w")
                log("match over. winner id:", w, "-> BOT", "WINS" if w == st["id"] else ("DRAW" if w == -1 else "LOSES"),
                    "| bot score", st["score"])
        elif t == "rematch_req":
            if m.get("id") != st["id"]:
                st["rm_active"] = True
                ok = not args.decline
                log("you asked for a rematch ->", "accepting in 1.5s" if ok else "declining in 1.5s")
                threading.Timer(1.5, lambda: send({"type": "rematch_resp", "ok": 1 if ok else 0})).start()
        elif t == "rematch_cancel":
            log("rematch cancelled:", m.get("why"))
            st["rm_active"] = False
            st["asked"] = False
        elif t == "emote":
            vlog("got emoji from player", m.get("id"), EMOJI[int(m.get("e", 0)) % 5] if str(m.get("e", "")).isdigit() else m.get("e"))
        elif t == "roster":
            log("roster:", [e.get("n") for e in m.get("p", [])])
