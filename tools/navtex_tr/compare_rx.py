# Every pattern the Turkish rules use, on every text they meet (and damaged copies), Python re against rx_dump.
import json, random, re, subprocess, sys, collections
sys.path.insert(0, '/home/pi/navtex_tr/corpus')
import tr_tr as T
seen = collections.defaultdict(set)
real = {n: getattr(re, n) for n in ('sub', 'search', 'match', 'fullmatch', 'findall', 'finditer', 'split')}
def spy(n):
    def f(p, *a, **k):
        s = a[1] if n == 'sub' else a[0]
        if isinstance(p, str) and isinstance(s, str) and '\n' not in s: seen[p].add(s)
        return real[n](p, *a, **k)
    return f
for n in real: setattr(re, n, spy(n))
orig_finditer = T.POS.finditer; orig_sub = T.POS.sub
D = json.load(open('/home/pi/navtex_tr/corpus/copies.json'))
TX = [max((c['texte'] for c in v), key=len) for k, v in sorted(D.items()) if k.startswith('HF:M')]
for tx in TX:
    T.modele(tx)
    for l in T.paragraphes(tx): T.tr_ligne(l)
for n, f in real.items(): setattr(re, n, f)
seen[T.POS.pattern] |= {re.sub(r'\s+', ' ', tx.upper()) for tx in TX}
random.seed(3)
def abime(s):
    for _ in range(random.randint(1, 3)):
        i = random.randint(0, len(s)); s = s[:i] + random.choice(["'", ' ', '-', 'Z', '0', 'OCA', ' KADAR', 'A', 'é', '  ', ')', 'K ', 'D']) + s[i:]
    return s
bad = tot = 0
for p, ss in sorted(seen.items()):
    if '(?=' in p or '(?!' in p or '(?<' in p: continue   # look-around: the word cutting (mots), done by hand in navtr.c and checked by compare_tr.py
    ss = sorted(ss); ss = ss + [abime(x) for x in ss for _ in range(3)]
    py = [';'.join(' '.join(f'{a} {b}' for a, b in [m.span()] + [m.span(i) for i in range(1, m.re.groups + 1)]) for m in re.finditer(p, x)) + (';' if list(re.finditer(p, x)) else '') for x in ss]
    py = [re.sub(r'(\d+)', lambda m: str(len(x[:int(m.group(1))].encode())) if False else m.group(1), y) for y, x in zip(py, ss)]
    # spans in bytes for the C side
    def bspan(x, m): return ' '.join(f'{len(x[:a].encode()) if a >= 0 else -1} {len(x[:b].encode()) if b >= 0 else -1}' for a, b in [m.span()] + [m.span(i) for i in range(1, m.re.groups + 1)])
    py = [''.join(bspan(x, m) + ';' for m in re.finditer(p, x)) for x in ss]
    o = subprocess.run(['./rx_dump', p], input='\n'.join(ss).encode() + b'\n', capture_output=True)
    if o.returncode: print('  motif refusé :', p); bad += 1; continue
    cc = o.stdout.decode().split('\n')[:-1]
    d = [(x, a, b) for x, a, b in zip(ss, py, cc) if a != b]
    tot += len(ss); bad += len(d)
    if d: print(f'  {len(d)}/{len(ss)} différents : {p[:90]}'); [print('     ', repr(x)[:100], '\n        py', a[:120], '\n        c ', b[:120]) for x, a, b in d[:2]]
print(f'{len(seen)} motifs, {tot} textes, différences : {bad}')
sys.exit(1 if bad else 0)
