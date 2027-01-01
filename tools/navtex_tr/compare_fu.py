# Messages with several copies (and made-up damaged sets) through fusion.py and navfu_dump: all must match.
import json, random, subprocess, sys, collections
sys.path.insert(0, '/home/pi/navtex_tr/corpus')
import fusion as F
D = json.load(open('/home/pi/navtex_tr/corpus/copies.json'))
FREQ = F.FREQ
fq = '/tmp/claude-1000/s/232625675602/scratchpad/freq.tsv'
open(fq, 'w').write(''.join(f'{w}\t{n}\n' for w, n in sorted(FREQ.items(), key=lambda x: x[0].encode()) if '\t' not in w and '\n' not in w))
random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 2)
nf = int(sys.argv[2]) if len(sys.argv) > 2 else 3
sets = [[c['texte'] for c in v] for k, v in sorted(D.items()) if len(v) >= 2]
def abime(s):
    L = s.split('\n')
    for _ in range(random.randint(1, 6)):
        r = random.random(); i = random.randrange(len(L))
        if r < .15 and len(L) > 2: del L[i]
        elif r < .25: L.insert(i, ''.join(random.choice('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ') for _ in range(random.randint(3, 30))))
        else:
            l = L[i]; j = random.randint(0, len(l))
            L[i] = l[:j] + random.choice('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-\'') * random.randint(1, 2) + l[j + random.randint(0, 3):]
    return '\n'.join(L)
singles = [max((c['texte'] for c in v), key=len) for v in D.values() if len(v) == 1]
for _ in range(nf * len(sets)):
    b = random.choice(singles + [s[0] for s in sets])
    sets.append([abime(b) for _ in range(random.randint(2, 4))])
sets = [[x.replace('\x1e', '').replace('\x1f', '') for x in s] for s in sets]
P = []
for s in sets:
    t, n = F.fusion(s); P.append(f'{n}\x1f{t}')
o = subprocess.run(['./navfu_dump', fq], input=''.join('\x1f'.join(s) + '\x1e' for s in sets).encode(), capture_output=True)
C = o.stdout.decode().split('\x1e')[:-1]
bad = [(s, a, b) for s, a, b in zip(sets, P, C) if a != b]
print(f'réassemblage : {len(sets)} jeux de copies ({sum(1 for k, v in D.items() if len(v) >= 2)} réels) · identiques {len(sets) - len(bad)} · différents {len(bad)} · C rc={o.returncode} n={len(C)}')
for s, a, b in bad[:3]:
    A, B = a.split('\n'), b.split('\n')
    i = next((i for i, (u, v) in enumerate(zip(A, B)) if u != v), min(len(A), len(B)))
    print('  -- ligne', i, '\n     py', repr(A[i] if i < len(A) else None)[:160], '\n     c ', repr(B[i] if i < len(B) else None)[:160])
sys.exit(1 if bad or len(C) != len(sets) else 0)
