# Same logs through the Python prototype (build.py's decoupe, stations.py) and navmsg_dump: every copy must match.
import re, glob, subprocess, sys, collections
sys.path.insert(0, '/home/pi/navtex_tr/corpus')
from stations import station
src = open('/home/pi/navtex_tr/corpus/build.py').read()
g = {}; exec(src[:src.index('for fn, fq in SRC')], g)
SDR = [('/home/pi/navtex_sdr/navtex-518.0.txt', '518'), ('/home/pi/navtex_sdr/navtex-490.0.txt', '490')]
RAD = sorted(glob.glob('/home/pi/navtex_tr/ecoute/radio/navtex-*.txt'))
py = []
def run(flux, fq):
    g['copies'].clear(); g['decoupe'](flux, fq)
    for (f, i), v in g['copies'].items():
        for c in v:
            st = station(fq, i[0], c['texte'] + ' ')[0]   # + ' ' : an empty text still has its station (C), not in stations.py
            py.append((fq, i, c['t'] or '-', int(c['fin']), '?' if st.startswith('?') else st, c['texte']))
for fn, fq in SDR: run(g['lignes_sdr'](fn), fq)
for fn in RAD:
    ts = re.search(r'(\d{8})-(\d{6})', fn).groups(); t = f"{ts[0][:4]}-{ts[0][4:6]}-{ts[0][6:]} {ts[1][:2]}:{ts[1][2:4]}:{ts[1][4:]}"
    run(((t, l.rstrip('\n')) for l in open(fn, errors='ignore')), 'HF')
cc = []
for args in [['sdr', '518', SDR[0][0]], ['sdr', '490', SDR[1][0]], ['radio', 'HF'] + RAD]:
    o = subprocess.run(['./navmsg_dump'] + args, capture_output=True).stdout.decode('utf-8', 'ignore')
    for l in o.split('\n'):
        if not l: continue
        b, i, t, e, s, tx = l.split('\t', 5)
        cc.append((b, i, t, int(e), s, re.sub(r'\\(n|\\)', lambda m: '\n' if m.group(1) == 'n' else '\\', tx)))
P, C = collections.Counter(py), collections.Counter(cc)
print(f'Python : {len(py)} copies · C : {len(cc)} copies · identiques : {sum((P & C).values())}')
bad = list((P - C).elements())[:3], list((C - P).elements())[:3]
for x in bad[0]: print('  seulement Python :', repr(x)[:300])
for x in bad[1]: print('  seulement C      :', repr(x)[:300])
sys.exit(0 if P == C else 1)
