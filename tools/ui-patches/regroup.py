#!/usr/bin/env python3
# Rebuild a linear patch series as one patch per feature group.
# Every line of the final tree is attributed to the commit that last wrote it (git blame), every
# deleted base line to the commit that deleted it (git blame --reverse); a group's patch adds its
# lines and deletes its base lines, in final order. The last state is the tip's tree, byte for byte.
# Usage: regroup.py REPO BASE TIP GROUPS_PY OUTDIR
import subprocess, sys, os, re, runpy, collections, shutil
repo, base, tip, groups_py, outdir = sys.argv[1:6]
G = runpy.run_path(groups_py)
GROUPS, SPLITS, ABSORB = G['GROUPS'], G.get('SPLITS', {}), G.get('ABSORB', set())
def git(*a, inp=None, binary=False):
    p = subprocess.run(['git', '-C', repo, *a], capture_output=True, input=inp, text=not binary)
    if p.returncode: raise RuntimeError(' '.join(a) + '\n' + (p.stderr if not binary else p.stderr.decode()))
    return p.stdout
chain = git('rev-list', '--reverse', f'{base}..{tip}').split()
cnum = {c: int(git('log', '-1', '--format=%s', c)[:4]) for c in chain}
order = [name for name, _ in GROUPS]
gof = {n: name for name, ns in GROUPS for n in ns}
missing = set(cnum.values()) - set(gof)
assert not missing, f'commits without group: {sorted(missing)}'
nxt = {chain[i]: chain[i + 1] for i in range(len(chain) - 1)}
basesha, tipsha = git('rev-parse', base).strip(), git('rev-parse', tip).strip()

def blame(path, reverse=False):
    args = ['blame', '--porcelain'] + (['--reverse'] if reverse else []) + [f'{base}..{tip}', '--', path]
    out = git(*args, binary=True).split(b'\n')
    res, i, info = [], 0, {}
    while i < len(out) and out[i]:
        h = out[i].split(b' '); sha = h[0].decode(); orig, fin = int(h[1]), int(h[2])
        i += 1
        while not out[i].startswith(b'\t'):
            if out[i].startswith(b'boundary'): info.setdefault(sha, 'boundary')
            i += 1
        res.append((sha, orig, fin, out[i][1:]))
        i += 1
    return res

def lines_of(rev, path):
    try: data = git('show', f'{rev}:{path}', binary=True)
    except RuntimeError: return None
    return data.split(b'\n')   # last element '' when the file ends in a newline

files = [l for l in git('diff', '--name-only', '--no-renames', base, tip).split('\n') if l]
HUNK = re.compile(rb'^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@')
def track(f):
    """Follow every line of f through the chain. Returns (tags of the final lines, {base line: deleting commit}).
    A tag is ('base', n) or ('add', commit)."""
    b = lines_of(base, f)
    nb = 0 if b is None else len(b) - (1 if b[-1] == b'' else 0)
    tags = [('base', i) for i in range(1, nb + 1)]
    deleted = {}
    commits = git('log', '--format=%H', '--reverse', '--full-history', f'{base}..{tip}', '--', f).split()
    for c in commits:
        d = git('diff', '-U0', '--no-renames', '--no-color', f'{c}^', c, '--', f, binary=True).split(b'\n')
        hunks = []
        for ln in d:
            m = HUNK.match(ln)
            if m:
                a, bb, cc, dd = int(m[1]), int(m[2] or 1) if m[2] != b'0' else 0, int(m[3]), int(m[4] or 1) if m[4] != b'0' else 0
                hunks.append([a, bb, cc, dd, []])
            elif hunks and ln.startswith(b'+') and not ln.startswith(b'+++'):
                hunks[-1][4].append(ln[1:])
        for a, bb, cc, dd, added in reversed(hunks):   # bottom-up so positions stay valid
            start = a - 1 if bb else a                  # with bb == 0, a is the line after which to insert
            g = gof[cnum[c]]
            text = b'\n'.join(added).decode(errors='replace')
            for pat, grp in SPLITS.get(cnum[c], []):
                if re.search(pat, text):
                    g = grp
                    break
            if g in ABSORB:
                owners = collections.Counter(t[2] for t in tags[start:start + bb] if t[0] == 'add' and t[2] not in ABSORB)
                if owners: g = owners.most_common(1)[0][0]
            for t in tags[start:start + bb]:
                if t[0] == 'base': deleted[t[1]] = g
            tags[start:start + bb] = [('add', c, g)] * dd
    return tags, deleted, b, nb

TRIVIAL = {b'', b'{', b'*/', b'/**', b'*', b'break;', b'return;', b'#endif', b'#else', b')', b');'}
plan = {}
for f in files:
    tags, deleted, b, nb = track(f)
    t = lines_of(tip, f)
    nt = 0 if t is None else len(t) - (1 if t[-1] == b'' else 0)
    assert len(tags) == nt, (f, len(tags), nt)
    if t is not None:
        for k, tg in enumerate(tags):
            if tg[0] == 'base': assert b[tg[1] - 1] == t[k], (f, k)
    fgroup = [None if tg[0] == 'base' else tg[2] for tg in tags]
    # a short run of an absorbed group between two lines of one other group joins that group
    def nontrivial(q): return t[q].strip() not in TRIVIAL
    k = 0
    while k < len(tags):
        if fgroup[k] in ABSORB:
            j = k
            while j < len(tags) and fgroup[j] == fgroup[k]: j += 1
            p = next((fgroup[q] for q in range(k - 1, -1, -1) if nontrivial(q)), None)
            n = next((fgroup[q] for q in range(j, len(tags)) if nontrivial(q)), None)
            if p and p == n and p not in ABSORB and j - k <= 40:
                for q in range(k, j): fgroup[q] = p
            k = j
        else:
            k += 1
    # trivial added lines (braces, blank lines) go with the added line above, else the one below
    for k in range(len(tags)):
        if fgroup[k] and not nontrivial(k):
            if k > 0 and fgroup[k - 1]: fgroup[k] = fgroup[k - 1]
            elif k + 1 < len(tags) and fgroup[k + 1] and nontrivial(k + 1): fgroup[k] = fgroup[k + 1]
    # a line that only closes a brace goes with the line holding the matching opening brace
    if f.endswith(('.c', '.cpp', '.h', '.hpp')):
        stack, inblock = [], False
        for k in range(len(tags)):
            ln = t[k].decode(errors='replace')
            code = ''
            q = 0
            while q < len(ln):
                if inblock:
                    e = ln.find('*/', q)
                    if e < 0: q = len(ln); break
                    inblock = False; q = e + 2; continue
                ch = ln[q]
                if ln.startswith('//', q): break
                if ln.startswith('/*', q): inblock = True; q += 2; continue
                if ch in '"\'':
                    e = q + 1
                    while e < len(ln) and ln[e] != ch: e += 2 if ln[e] == '\\' else 1
                    q = e + 1; continue
                code += ch; q += 1
            closer = re.fullmatch(r'\s*\}[;,)\s]*', code) is not None
            for ch in code:
                if ch == '{': stack.append(k)
                elif ch == '}' and stack:
                    o = stack.pop()
                    if closer and fgroup[k] and fgroup[o] and fgroup[o] != fgroup[k]:
                        fgroup[k] = fgroup[o]
    items, bi = [], 1
    for k, tg in enumerate(tags):
        if tg[0] == 'base':
            assert tg[1] >= bi
            while bi < tg[1]: items.append(('del', deleted[bi], b[bi - 1])); bi += 1
            items.append(('keep', None, t[k])); bi = tg[1] + 1
        else:
            items.append(('add', fgroup[k], t[k]))
    while bi <= nb: items.append(('del', deleted[bi], b[bi - 1])); bi += 1
    plan[f] = (items, b is not None, t is not None, (t[-1] == b'' if t is not None else None), (b[-1] == b'' if b is not None else None))

used = collections.Counter()
for f, (items, *_r) in plan.items():
    for kind, g, _t in items:
        if g: used[g] += 1
unknown = set(used) - set(order)
assert not unknown, unknown

work = os.path.abspath(os.path.join(outdir, 'work'))
assert not os.path.exists(work), work
subprocess.run(['git', 'clone', '-q', '--shared', '--no-checkout', os.path.abspath(repo), work], check=True)
subprocess.run(['git', '-C', work, 'checkout', '-q', '--detach', basesha], check=True)
subprocess.run(['git', '-C', work, 'config', 'user.name', 'regroup'], check=True)
subprocess.run(['git', '-C', work, 'config', 'user.email', 'regroup@localhost'], check=True)
def wgit(*a):
    p = subprocess.run(['git', '-C', work, *a], capture_output=True, text=True)
    if p.returncode: raise RuntimeError(p.stderr)
    return p.stdout
present = []
for gi, g in enumerate(order):
    have = set(order[:gi + 1])
    touched = False
    for f, (items, inb, int_, tnl, bnl) in plan.items():
        if not any(x[1] == g for x in items): continue
        touched = True
        out = [x[2] for x in items if x[0] == 'keep' or (x[0] == 'del' and x[1] not in have) or (x[0] == 'add' and x[1] in have)]
        p = os.path.join(work, f)
        complete = all((x[0] != 'add' or x[1] in have) and (x[0] != 'del' or x[1] in have) for x in items)
        if not out and not (int_ and complete):
            if os.path.exists(p): os.remove(p)
            continue
        os.makedirs(os.path.dirname(p), exist_ok=True)
        data = b'\n'.join(out)
        # trailing newline: the final file's when complete, else the base's (or yes for new files)
        nl = tnl if complete else (bnl if inb else True)
        if nl: data += b'\n'
        open(p, 'wb').write(data)
    if not touched: continue
    wgit('add', '-A')
    wgit('commit', '-q', '--allow-empty', '-m', g)
    present.append(g)
final = wgit('rev-parse', 'HEAD^{tree}').strip()
want = git('rev-parse', f'{tip}^{{tree}}').strip()
print('final tree identical:', final == want)
if final != want:
    print(wgit('diff', '--stat', 'HEAD', want)); sys.exit(1)
pdir = os.path.join(outdir, 'patches'); os.makedirs(pdir, exist_ok=True)
revs = wgit('rev-list', '--reverse', f'{base}..HEAD').split()
for i, (c, g) in enumerate(zip(revs, present), 1):
    diff = wgit('diff', '--no-color', '--no-renames', '--full-index', '--binary', f'{c}^', c)
    open(os.path.join(pdir, f'{i:04d}-{g}.patch'), 'w').write(diff)
    st = wgit('diff', '--shortstat', f'{c}^', c).strip()
    print(f'{i:04d}-{g}: {st}')
