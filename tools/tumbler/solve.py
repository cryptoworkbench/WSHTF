import sys
from collections import deque


def parse(text):
    levels = []
    cur = None
    for ln, raw in enumerate(text.split("\n"), 1):
        line = raw.rstrip()
        if not line.strip() or line.lstrip().startswith(";"):
            continue
        if line.startswith("level"):
            cur = {"name": line[5:].strip(), "grid": [], "sw": {}}
            levels.append(cur)
            continue
        if line.startswith("switch"):
            p = line.split()
            n = int(p[1])
            cur["sw"][n] = (
                ("hard" in p),
                "open" if "open" in p else "close" if "close" in p else "toggle",
            )
            continue
        cur["grid"].append(line)
    return levels


def solve(L):
    g = L["grid"]
    H = len(g)
    W = max(map(len, g))
    g = [r.ljust(W, ".") for r in g]
    groups = {}
    for y in range(H):
        for x in range(W):
            c = g[y][x]
            if c == "S":
                s = (x, y)
            if c == "G":
                goal = (x, y)
            if c.lower() in "abcdefgh" and c.isalpha():
                groups.setdefault(c.lower(), []).append((x, y))
    init = 0
    for k in groups:
        if any(g[y][x].isupper() for x, y in groups[k]):
            init |= 1 << (ord(k) - 97)

    def tile(x, y, m):
        if not (0 <= x < W and 0 <= y < H):
            return None
        c = g[y][x]
        if c in ". ":
            return None
        if c.isalpha() and c.lower() in "abcdefgh":
            return c if m >> (ord(c.lower()) - 97) & 1 else None
        return c

    start = (s[0], s[1], 0, init)
    seen = {start: None}
    q = deque([start])
    D = [(1, 0, "R"), (-1, 0, "L"), (0, 1, "D"), (0, -1, "U")]
    while q:
        st = q.popleft()
        x, y, o, m = st
        for dx, dy, nm in D:
            if o == 0:
                if dx == 1:
                    nx, ny, no = x + 1, y, 1
                elif dx == -1:
                    nx, ny, no = x - 2, y, 1
                elif dy == 1:
                    nx, ny, no = x, y + 1, 2
                else:
                    nx, ny, no = x, y - 2, 2
            elif o == 1:
                if dx == 1:
                    nx, ny, no = x + 2, y, 0
                elif dx == -1:
                    nx, ny, no = x - 1, y, 0
                else:
                    nx, ny, no = x, y + dy, 1
            else:
                if dy == 1:
                    nx, ny, no = x, y + 2, 0
                elif dy == -1:
                    nx, ny, no = x, y - 1, 0
                else:
                    nx, ny, no = x + dx, y, 2
            cells = [(nx, ny)] + (
                [(nx + 1, ny)] if no == 1 else [(nx, ny + 1)] if no == 2 else []
            )
            ts = [tile(cx, cy, m) for cx, cy in cells]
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
                return "".join(reversed(path))
            nm2 = m
            for (cx, cy), t in zip(cells, ts):
                if t.isdigit():
                    n = int(t)
                    hard, mode = L["sw"].get(n, (False, "toggle"))
                    if hard and no != 0:
                        continue
                    b = 1 << (n - 1)
                    nm2 = (
                        nm2 ^ b
                        if mode == "toggle"
                        else nm2 | b if mode == "open" else nm2 & ~b
                    )
            if any(tile(cx, cy, nm2) is None for cx, cy in cells):
                continue
            ns = (nx, ny, no, nm2)
            if ns not in seen:
                seen[ns] = (st, nm)
                q.append(ns)
    return None


for i, L in enumerate(parse(open(sys.argv[1]).read()), 1):
    r = solve(L)
    W = max(map(len, L["grid"]))
    print(i, L["name"], f"{W}x{len(L['grid'])}", len(r) if r else "UNSOLVABLE", r)
