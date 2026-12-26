#!/usr/bin/env python3
"""Loops of the McGill Billboard annotations (CC0) as Progressor presets, in C or Am.
Usage: billboard.py CORPUS OUT.tsv      (CORPUS holds billboard-2.0-index.csv and billboard-2.0-salami_chords)"""
import csv, re, sys, collections, pathlib
NOTES = {'C':0,'D':2,'E':4,'F':5,'G':7,'A':9,'B':11}
FLAT = ["C","Db","D","Eb","E","F","F#","G","Ab","A","Bb","B"]
KIND = {'maj':'','min':'m','7':'7','maj7':'maj7','min7':'m7','dim':'dim','aug':'aug','sus4':'sus4','sus2':'sus2','9':'9','maj9':'maj9','min9':'m9',
        'maj6':'6','min6':'m6','13':'13','min11':'m11','hdim7':'m7b5','dim7':'dim7','minmaj7':'mmaj7','5':'5','1':'','maj6(9)':'69','maj(9)':'add9','maj(2)':'add9',
        'min(9)':'madd9','min(2)':'madd9','sus4(b7)':'7sus4','sus4(b7,9)':'9sus4','7(#9)':'7#9','7(b9)':'7b9','aug(b7)':'7#5','11':'9sus4','maj(11)':'add11','maj13':'maj9','min13':'m9',
        '7(13)':'13','maj7(#11)':'maj7#11','5(b7)':'7','min(6)':'m6','maj(4)':'add11','sus4(9)':'sus4','7(b5)':'7b5','7(#5)':'7#5','maj(b7)':'7','sus2(b7)':'9sus4','min7(11)':'m11','min7(4)':'m11'}
DEG = {'1':0,'2':2,'3':4,'4':5,'5':7,'6':9,'7':11,'9':14}
METRE = {'4/4':(16,4),'12/8':(16,4),'3/4':(12,3),'6/8':(12,2),'2/4':(8,2)}
def pc(s):
    v = NOTES[s[0]]
    for c in s[1:]: v += 1 if c == '#' else -1
    return v % 12
def chord(t, tonic):
    m = re.fullmatch(r"([A-G][#b]*):([^/]+)(?:/([#b]*)(\d+))?", t)
    if not m: return None
    kind = KIND.get(m[2])
    if kind is None: return None
    root = (pc(m[1]) - tonic) % 12; bass = None
    if m[4]:
        if m[4] not in DEG: return None
        bass = (root + DEG[m[4]] + m[3].count('#') - m[3].count('b')) % 12
    return (root, kind, bass)
def bars(body, tonic, metre):
    out = []
    for seg in body.split('|')[1:-1]:
        seg = seg.strip(); met = metre
        m = re.match(r"\((\d+/\d+)\)\s*", seg)
        if m: met = m[1]; seg = seg[m.end():]
        if met not in METRE or not seg: return None
        length, beats = METRE[met]; words = seg.split()
        if len(words) == 1: cs = [(chord(words[0], tonic), length)]
        elif len(words) == 2 and beats % 2 == 0: cs = [(chord(w, tonic), length // 2) for w in words]
        elif len(words) == beats:
            cs = []
            for w in words:
                if w == '.':
                    if not cs: return None
                    cs[-1] = (cs[-1][0], cs[-1][1] + length // beats)
                else: cs.append((chord(w, tonic), length // beats))
        else: return None
        if any(c is None for c, _ in cs): return None
        merged = []
        for c, l in cs:
            if merged and merged[-1][0] == c: merged[-1] = (c, merged[-1][1] + l)
            else: merged.append((c, l))
        out.append(tuple(merged))
    return out
def sections(path):
    tonic, metre, cur, all_ = None, None, None, []
    for line in open(path):
        line = line.rstrip('\n')
        if line.startswith('#'):
            if 'tonic:' in line: tonic = pc(line.split('tonic:')[1].strip())
            if 'metre:' in line: metre = line.split('metre:')[1].strip()
            continue
        if '\t' not in line: continue
        rest = line.split('\t', 1)[1]; head = rest.split('|')[0]
        m = re.search(r"[A-Z]'*, ([a-z -]+)", head)
        if m: cur = [m[1].strip(), [], True]; all_.append(cur)
        if '|' not in rest or cur is None: continue
        rep = re.search(r"\|[^|]*x(\d+)", rest[rest.rindex('|'):])
        b = bars(rest[rest.index('|'):rest.rindex('|') + 1], tonic, metre)
        if b is None: cur[2] = False; continue
        cur[1] += b * (int(rep[1]) if rep else 1)
    return all_
def loop(b):
    for p in (2, 3, 4, 6, 8, 12, 16):
        if len(b) >= p * 2 - (p > 2) and all(b[i] == b[i - p] for i in range(p, len(b))): return b[:p]
    if len(b) <= 12: return b
    return b[:8]
def text(b, shift):
    return ' '.join(FLAT[(c[0] + shift) % 12] + c[1] + ('' if c[2] is None or c[2] == c[0] else '/' + FLAT[(c[2] + shift) % 12]) + ('' if l == 16 else f':{l}') for bar in b for c, l in bar)
root = pathlib.Path(sys.argv[1]); done = {}
rows = [r for r in csv.DictReader(open(root / 'billboard-2.0-index.csv')) if r['title']]
for r in rows:
    f = root / 'billboard-2.0-salami_chords' / f"{int(r['id']):04d}" / 'salami_chords.txt'
    song = (r['title'], r['artist'])
    if song in done or not f.exists(): continue
    got, seen, per = [], set(), collections.Counter()
    for name, b, ok in sections(f):
        kind = {'verse':'Verse','chorus':'Chorus','refrain':'Chorus','bridge':'Bridge','pre-chorus':'Pre-Chorus','intro':'Intro','main theme':'Theme','theme':'Theme','outro':'Outro'}.get(name)
        if not ok or not kind or len(b) < 2: continue
        l = loop(b); flat = [c for bar in l for c, _ in bar]
        if len(set(flat)) < 2 or not 2 <= len(flat) <= 16: continue
        ones = [c[1] for c in flat if c[0] == 0]
        minor = sum(k.startswith('m') and not k.startswith('maj') for k in ones) > len(ones) / 2 if ones else sum(c[0] in (3, 8, 10) for c in flat) > sum(c[0] in (4, 9, 2) for c in flat)
        t = text(l, 9 if minor else 0)
        if t in seen or per[kind]: continue
        seen.add(t); per[kind] += 1; got.append((kind, 'Am' if minor else 'C', t))
    done[song] = (r['chart_date'][:4], int(r['peak_rank'] or 100), got)
with open(sys.argv[2], 'w') as o:
    for (t, a), (y, p, got) in sorted(done.items(), key=lambda x: x[0][1]):
        for k, key, c in got: o.write('\t'.join([a, t, y, str(p), k, key, c]) + '\n')
print(len(done), 'songs', sum(len(x[2]) for x in done.values()), 'loops')
