# Every distinct line of the corpus through the 8 translators, Python prototype against navtr_dump: all must match.
import json, subprocess, sys, time
sys.path.insert(0, '/home/pi/navtex_tr/corpus')
import tr_en as E, tr_nl as N, tr_xx as X
import os
E.CIBLE = os.environ.get('NAVTR_CIBLE') or 'fr'   # NAVTR_CIBLE=en: into English (the C reads it too)

E.NOMS.update(N.NOMS)
D = json.load(open('/home/pi/navtex_tr/corpus/copies.json'))
L = sorted({l.strip() for v in D.values() for c in v for l in c['texte'].split('\n') if l.strip() and '\t' not in l})
only = sys.argv[1:] or ['en', 'nl', 'de', 'es', 'it', 'hr', 'pt', 'el']
if E.CIBLE == 'en': only = [x for x in only if x != 'en']   # English stays English
XX = {'de': 'allemand', 'es': 'espagnol', 'it': 'italien', 'hr': 'croate', 'pt': 'portugais', 'el': 'grec'}
bad_all = 0
for lg in only:
    t0 = time.time()
    if lg == 'en': py = [(int(E.est_meteo_ligne(l)),) + E.tr_ligne(l, E.est_meteo_ligne(l))[1:] + (E.tr_ligne(l, E.est_meteo_ligne(l))[0],) for l in L]
    elif lg == 'nl': py = [(0,) + N.tr_ligne(l)[1:] + (N.tr_ligne(l)[0],) for l in L]
    else: py = [(0,) + X.tr_ligne(l, XX[lg])[1:] + (X.tr_ligne(l, XX[lg])[0],) for l in L]
    o = subprocess.run(['./navtr_dump', lg], input='\n'.join(L).encode() + b'\n', capture_output=True).stdout.decode()
    cc = [tuple(int(x) for x in r.split('\t', 3)[:3]) + (r.split('\t', 3)[3],) for r in o.split('\n')[:-1]]
    bad = [(l, p, c) for l, p, c in zip(L, py, cc) if p != c]
    if len(cc) != len(L): print(lg, 'lignes C', len(cc), '≠', len(L))
    print(f'{lg} : {len(L)} lignes, identiques {len(L) - len(bad)}  ({time.time() - t0:.0f} s)')
    for l, p, c in bad[:4]: print('   ', repr(l)[:120], '\n      py', repr(p)[:200], '\n      c ', repr(c)[:200])
    bad_all += len(bad) + abs(len(cc) - len(L))
sys.exit(1 if bad_all else 0)
