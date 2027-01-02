# The Turkish notices (every copy, and damaged ones) through tr_tr.py and navtr_tr_dump: all must match.
import json, random, subprocess, sys
sys.path.insert(0, '/home/pi/navtex_tr/corpus')
import tr_tr as T
import os
import tr_en as E
E.CIBLE = os.environ.get('NAVTR_CIBLE') or 'fr'   # NAVTR_CIBLE=en: into English (the C reads it too)

D = json.load(open('/home/pi/navtex_tr/corpus/copies.json'))
TX = sorted({c['texte'] for k, v in D.items() if k.startswith('HF:') for c in v})
random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 5)
BITS = ["'", " ", "-", "Z", "0", " OCA ", " KADAR", "A", "  ", ")", " K ", " D", "\n", "\n\n", "1.", "B)", " MAR 27", " MAY 27", " ODA 27", " HARIC ",
        " SONMUSTUR", " MEVKIINDEKI ", " FENERI", " SAMANDIRALARI", " GECICI", " ATIS", " BU BILDIRI 08 OCA 27 SAAT 1700Z'DE YURURLUKTEN KALDIRILACAKTIR",
        " 1234/26 SAYILI NAVTEX MESAJI YURURLUKTEN KALDIRILMISTIR", " 0500Z'DAN 1600Z'YA KADAR", " 40 02.85 K 026 07.28 D", " ISIKLI", " MAYIN", " RAPOR EDILMISTIR",
        " ARASTIRMA", " CALISMA", " GEMISI ", " 2 MIL", " GECILMESI", "ETKISIZ", " GGECICI", " NO: 12", " (", " ) "]
def abime(s):
    for _ in range(random.randint(1, 5)):
        i = random.randint(0, len(s)); r = random.random()
        if r < .6: s = s[:i] + random.choice(BITS) + s[i:]
        elif r < .8: s = s[:i] + random.choice('ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,-/\':;()') + s[i:]
        else: s = s[:i] + s[i + random.randint(1, 8):]
    return s
ALL = TX + [abime(x) for x in TX for _ in range(int(sys.argv[2]) if len(sys.argv) > 2 else 40)]
ALL = [x.replace('\x1e', '').replace('\x1f', '') for x in ALL]
def py(tx):
    m = T.modele(tx); p = T.paragraphes(tx)
    out = ['M'] + (m if m else ['NONE']) + [f'P{len(p)}']
    for l in p:
        s, k, u = T.tr_ligne(l); out += [l, f'{k} {u} {s}']
    return '\x1f'.join(out)
P = []
for x in ALL:
    try: P.append(py(x))
    except Exception as e: P.append('CRASH ' + type(e).__name__)
o = subprocess.run(['./navtr_tr_dump'], input=('\x1e'.join(ALL) + '\x1e').encode(), capture_output=True)
C = o.stdout.decode().split('\x1e')[:-1]
bad = [(x, a, b) for x, a, b in zip(ALL, P, C) if a != b and not a.startswith('CRASH')]
print(f'turc ({E.CIBLE}) : {len(TX)} avis + {len(ALL) - len(TX)} abîmés · identiques {len(ALL) - len(bad) - sum(a.startswith("CRASH") for a in P)} · différents {len(bad)} · plantages Python {sum(a.startswith("CRASH") for a in P)} · C rc={o.returncode} n={len(C)}')
for x, a, b in bad[:3]:
    A, B = a.split('\x1f'), b.split('\x1f')
    i = next((i for i, (u, v) in enumerate(zip(A, B)) if u != v), min(len(A), len(B)))
    print('  --', repr(x)[:200]); print('     py', A[max(0, i - 1):i + 1]); print('     c ', B[max(0, i - 1):i + 1])
sys.exit(1 if bad or len(C) != len(ALL) else 0)
