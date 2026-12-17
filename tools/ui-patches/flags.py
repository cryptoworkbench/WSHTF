#!/usr/bin/env python3
# Rewrite LVGL's deprecated flag calls the way device-ui 35f4e6d ("fix lvgl 9.6 warnings") did:
#   lv_obj_add_flag(o, LV_OBJ_FLAG_FOO)        -> lv_obj_set_foo(o, true)
#   lv_obj_remove_flag / lv_obj_clear_flag     -> lv_obj_set_foo(o, false)
#   lv_obj_set_flag / lv_obj_update_flag(o,F,v)-> lv_obj_set_foo(o, v)
#   lv_obj_has_flag(o, LV_OBJ_FLAG_FOO)        -> lv_obj_is_foo(o)
#   a whole statement add/remove with A | B | C -> one statement per flag
# Usage: flags.py LVGL_DIR FILE...   (rewrites the files in place)
import re, sys, glob, os
lvgl = sys.argv[1]
hdr = ''
for f in glob.glob(os.path.join(lvgl, 'include/lvgl/core/*.h')):
    hdr += open(f, errors='replace').read()
SET = set(re.findall(r'void lv_obj_set_([a-z_0-9]+)\(lv_obj_t \* obj, bool', hdr))
IS = set(re.findall(r'bool lv_obj_is_([a-z_0-9]+)\(const lv_obj_t \* obj\)', hdr))
FUN = re.compile(r'lv_obj_(add|remove|clear|has|set|update)_flag\(')
def close(s, i):
    d = 1
    for j in range(i, len(s)):
        if s[j] in '([{': d += 1
        elif s[j] in ')]}':
            d -= 1
            if d == 0: return j
    return -1
def split(a, sep=','):
    out, d, cur = [], 0, ''
    for c in a:
        if c in '([{': d += 1
        elif c in ')]}': d -= 1
        if c == sep and d == 0: out.append(cur); cur = ''
        else: cur += c
    out.append(cur)
    return out
def flags_of(expr):
    e = ' '.join(expr.split())
    m = re.fullmatch(r'(?:static_cast<lv_obj_flag_t>|lv_obj_flag_t|\(lv_obj_flag_t\))?\s*\((.*)\)', e)
    if m: e = m.group(1)
    parts = [p.strip() for p in split(e, '|')]
    names = []
    for p in parts:
        m = re.fullmatch(r'LV_OBJ_FLAG_([A-Z0-9_]+)', p)
        if not m: return None
        names.append(m.group(1).lower())
    return names
def conv(s):
    out, pos = [], 0
    for m in FUN.finditer(s):
        if m.start() < pos: continue
        e = close(s, m.end())
        if e < 0: continue
        a = split(s[m.end():e]); kind = m.group(1)
        obj = ' '.join(a[0].split())
        names = flags_of(a[1]) if len(a) >= 2 else None
        if not names: continue
        new = None
        if kind == 'has' and len(a) == 2 and len(names) == 1 and names[0] in IS:
            new = f'lv_obj_is_{names[0]}({obj})'
        elif kind in ('set', 'update') and len(a) == 3 and len(names) == 1 and names[0] in SET:
            new = f'lv_obj_set_{names[0]}({obj}, {" ".join(a[2].split())})'
        elif kind in ('add', 'remove', 'clear') and len(a) == 2 and all(n in SET for n in names):
            v = 'true' if kind == 'add' else 'false'
            if len(names) == 1:
                new = f'lv_obj_set_{names[0]}({obj}, {v})'
            else:
                ls = s.rfind('\n', 0, m.start()) + 1
                ind = s[ls:m.start()]
                if ind.strip() or not s[e + 1:].startswith(';'): continue
                if not re.fullmatch(r'[A-Za-z_][\w.\[\]>-]*', obj): continue
                new = (';\n' + ind).join(f'lv_obj_set_{n}({obj}, {v})' for n in names)
        if new is None: continue
        out.append(s[pos:m.start()]); out.append(new); pos = e + 1
    out.append(s[pos:])
    return ''.join(out)
for f in sys.argv[2:]:
    if not os.path.exists(f): continue
    t = open(f).read(); n = conv(t)
    if n != t: open(f, 'w').write(n)
