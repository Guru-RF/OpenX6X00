# copies.json (the corpus) as a store file of navstore.c: python3 corpus_store.py out
import json, sys, datetime
D = json.load(open('/home/pi/navtex_tr/corpus/copies.json'))
F = {'518': 518000, '490': 490000}
out = []
for k, v in D.items():
    fq, mid = k.split(':')
    for c in v:
        try: t = int(datetime.datetime.fromisoformat(c['t']).replace(tzinfo=datetime.timezone.utc).timestamp()) if c['t'] else 0
        except Exception: t = 0
        f = F.get(fq, 4209500)
        out.append((t, f, mid, c['texte']))
out.sort()
open(sys.argv[1], 'w').write(''.join(f'\x1e{t} {f} {m}\n{x}\n' for t, f, m, x in out))
print(len(out), 'copies')
