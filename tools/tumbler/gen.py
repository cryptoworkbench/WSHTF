import random
import sys
from collections import deque

D = [(1, 0, "R"), (-1, 0, "L"), (0, 1, "D"), (0, -1, "U")]


def step(x, y, o, dx, dy):
    if o == 0:
        if dx == 1:
            return x + 1, y, 1
        if dx == -1:
            return x - 2, y, 1
        if dy == 1:
            return x, y + 1, 2
        return x, y - 2, 2
    if o == 1:
        if dx == 1:
            return x + 2, y, 0
        if dx == -1:
            return x - 1, y, 0
        return x, y + dy, 1
    if dy == 1:
        return x, y + 2, 0
    if dy == -1:
        return x, y - 1, 0
    return x + dx, y, 2


def cells(x, y, o):
    return [(x, y)] + ([(x + 1, y)] if o == 1 else [(x, y + 1)] if o == 2 else [])


def solve(g, sw, freeze=False, need_used=False):
    H = len(g)
    W = len(g[0])
    s = goal = None
    init = 0
    for y in range(H):
        for x in range(W):
            c = g[y][x]
            if c == "S":
                s = (x, y)
            if c == "G":
                goal = (x, y)
            if "A" <= c <= "H":
                init |= 1 << (ord(c) - 65)
    if not s or not goal:
        return None, None

    def tile(x, y, m):
        if not (0 <= x < W and 0 <= y < H):
            return None
        c = g[y][x]
        if c == ".":
            return None
        if c.isalpha() and c.lower() in "abcdefgh":
            return c if m >> (ord(c.lower()) - 97) & 1 else None
        return c

    st0 = (s[0], s[1], 0, init)
    seen = {st0: None}
    q = deque([st0])
    touched = set(cells(s[0], s[1], 0))
    while q:
        st = q.popleft()
        x, y, o, m = st
        for dx, dy, nm in D:
            nx, ny, no = step(x, y, o, dx, dy)
            cs = cells(nx, ny, no)
            ts = [tile(cx, cy, m) for cx, cy in cs]
            if None in ts:
                continue
            if no == 0 and ts[0] == "~":
                continue
            if no == 0 and ts[0] == "G":
                path = [nm]
                p = st
                while seen[p]:
                    p, mv = seen[p]
                    path.append(mv)
                return "".join(reversed(path)), touched | {(nx, ny)}
            m2 = m
            if not freeze:
                for (cx, cy), t in zip(cs, ts):
                    if t.isdigit():
                        n = int(t)
                        hard, mode = sw.get(n, (False, "toggle"))
                        if hard and no != 0:
                            continue
                        b = 1 << (n - 1)
                        m2 = (
                            m2 ^ b
                            if mode == "toggle"
                            else m2 | b if mode == "open" else m2 & ~b
                        )
            if any(tile(cx, cy, m2) is None for cx, cy in cs):
                continue
            ns = (nx, ny, no, m2)
            if ns not in seen:
                seen[ns] = (st, nm)
                q.append(ns)
                touched.update(cs)
    return None, touched


def score(g, sw, feat):
    r, t = solve(g, sw)
    if not r:
        return -1, None
    if feat.get("sw") and solve(g, sw, freeze=True)[0]:
        return -1, None  # the switch must be needed
    if feat.get("frag"):
        g2 = [row.replace("~", "#") for row in g]
        r2, _ = solve(g2, sw)
        if r2 and len(r2) >= len(r):
            return -1, None  # thin floor must matter
    n = sum(c != "." for row in g for c in row)
    letters = sum(c.isalpha() and c not in "SG" for row in g for c in row)
    frag = sum(c == "~" for row in g for c in row)
    return (
        len(r)
        - 0.05 * n
        - 0.6 * max(0, letters - 3 * max(1, feat.get("sw", 0)))
        - 0.15 * frag,
        r,
    )


def gen(W, H, feat, iters, seed):
    rnd = random.Random(seed)
    best = None
    for restart in range(6):
        g = [["."] * W for _ in range(H)]
        for y in range(H):
            for x in range(W):
                if rnd.random() < 0.55:
                    g[y][x] = "#"

        def put(c):
            while True:
                x, y = rnd.randrange(W), rnd.randrange(H)
                if g[y][x] in ".#":
                    g[y][x] = c
                    return

        put("S")
        put("G")
        sw = {}
        for k in range(feat.get("sw", 0)):
            put(str(k + 1))
            L = "abcdefgh"[k]
            put(L)
            sw[k + 1] = (k < feat.get("hard", 0), "toggle")
        gs = lambda: ["".join(r) for r in g]
        cur, _ = score(gs(), sw, feat)
        for it in range(iters):
            x, y = rnd.randrange(W), rnd.randrange(H)
            old = g[y][x]
            if old in "SG" or old.isdigit():
                # move it
                x2, y2 = rnd.randrange(W), rnd.randrange(H)
                if g[y2][x2] not in ".#":
                    continue
                o2 = g[y2][x2]
                g[y2][x2] = old
                g[y][x] = "#"
                s, _ = score(gs(), sw, feat)
                if s >= cur:
                    cur = s
                else:
                    g[y][x] = old
                    g[y2][x2] = o2
                continue
            opts = [".", "#", "#"]
            if feat.get("frag"):
                opts.append("~")
            if feat.get("sw"):
                for k in range(feat["sw"]):
                    opts.append("abcdefgh"[k])
                    opts.append("ABCDEFGH"[k]) if feat.get("open") else None
            new = rnd.choice(opts)
            if new == old:
                continue
            g[y][x] = new
            s, _ = score(gs(), sw, feat)
            if s >= cur:
                cur = s
            else:
                g[y][x] = old
        if best is None or cur > best[0]:
            best = (cur, gs(), sw)
    cur, g, sw = best
    r, t = solve(g, sw)
    if not r:
        return None
    # remove squares the block never touches
    g = [
        "".join(c if c in "SG" or (x, y) in t else "." for x, c in enumerate(row))
        for y, row in enumerate(g)
    ]
    r, _ = solve(g, sw)
    # trim empty edges
    while g and set(g[0]) == {"."}:
        g = g[1:]
    while g and set(g[-1]) == {"."}:
        g = g[:-1]
    while all(r0[0] == "." for r0 in g):
        g = [r0[1:] for r0 in g]
    while all(r0[-1] == "." for r0 in g):
        g = [r0[:-1] for r0 in g]
    return g, sw, solve(g, sw)[0]


if __name__ == "__main__":
    W, H, iters, seed = map(int, sys.argv[1:5])
    feat = eval(sys.argv[5]) if len(sys.argv) > 5 else {}
    res = gen(W, H, feat, iters, seed)
    if not res:
        print("none")
        sys.exit()
    g, sw, r = res
    print(len(r), r)
    for row in g:
        print(row)
    for n, (h, m) in sw.items():
        if h:
            print(f"switch {n} hard")
