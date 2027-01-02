# Damaged lines (the corpus's, mutated) through both: the rare paths of the rules.
import json, random, subprocess, sys
sys.path.insert(0, '/home/pi/navtex_tr/corpus')
import tr_en as E, tr_nl as N, tr_xx as X
import os
E.CIBLE = os.environ.get('NAVTR_CIBLE') or 'fr'   # NAVTR_CIBLE=en: into English (the C reads it too)

E.NOMS.update(N.NOMS)
random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 1)
D = json.load(open('/home/pi/navtex_tr/corpus/copies.json'))
L = sorted({l.strip() for v in D.values() for c in v for l in c['texte'].split('\n') if l.strip() and '\t' not in l})
BITS = [" '", "' ", ".", ". ", ".  A", " NO. 5", "NR.5", " A/P ", "WITHIN A RADIUS OF ", " SW-W WINDS", " N OR NE WINDS", " 51-22.5N 003-10,7E ", "5 UIT ZUIDWEST",
        " vers ", "'A B'", "' L07'", "(  ", " ,", "24-HR", "12/UTC", "0930UTC", " M ", " 3RD ", " de ", "§", " é", " 0 ", "NAV. WARN. ", "NAUT.WARN.", " à à ", " GALE 8 ", " MOD ", "VIS "]
out = []
for _ in range(6000):
    l = random.choice(L)
    for _ in range(random.randint(1, 4)):
        i = random.randint(0, len(l)); r = random.random()
        if r < .5: l = l[:i] + random.choice(BITS) + l[i:]
        elif r < .8: l = l[:i] + random.choice('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,-/\':;()') + l[i:]
        else: l = l[:i] + l[i + random.randint(1, 5):]
    l = l.strip()
    if l and '§' not in l: out.append(l)
XX = {'de': 'allemand', 'es': 'espagnol', 'it': 'italien', 'hr': 'croate', 'pt': 'portugais', 'el': 'grec'}
tot = 0
for lg in ['en', 'nl', 'de', 'it'][E.CIBLE == 'en':]:
    f = {'en': lambda l: (int(E.est_meteo_ligne(l)),) + E.tr_ligne(l, E.est_meteo_ligne(l))[1:] + (E.tr_ligne(l, E.est_meteo_ligne(l))[0],),
         'nl': lambda l: (0,) + N.tr_ligne(l)[1:] + (N.tr_ligne(l)[0],)}.get(lg, lambda l: (0,) + X.tr_ligne(l, XX[lg])[1:] + (X.tr_ligne(l, XX[lg])[0],))
    py = []
    for l in out:
        try: py.append(f(l))
        except Exception as e: py.append(('crash', type(e).__name__))
    o = subprocess.run(['./navtr_dump', lg], input='\n'.join(out).encode() + b'\n', capture_output=True).stdout.decode()
    cc = [tuple(int(x) for x in r.split('\t', 3)[:3]) + (r.split('\t', 3)[3],) for r in o.split('\n')[:-1]]
    bad = [(l, p, c) for l, p, c in zip(out, py, cc) if p != c and p[0] != 'crash']
    print(f'{lg} : {len(out)} lignes abîmées, différentes {len(bad)}, plantages Python {sum(p[0] == "crash" for p in py)}')
    for l, p, c in bad[:5]: print('   ', repr(l)[:140], '\n      py', repr(p)[:220], '\n      c ', repr(c)[:220])
    tot += len(bad)
sys.exit(1 if tot else 0)
