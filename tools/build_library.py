#!/usr/bin/env python3
"""Puts the preset library together: presets/library.txt and src/library_data.h. Usage: build_library.py BILLBOARD.tsv (made by billboard.py)"""
import re, sys, pathlib, collections
top = pathlib.Path(__file__).resolve().parent.parent
RENAME = {'TRANCE EDM':'TRANCE + EDM','GAME ANIME':'GAME + ANIME'}
ORDER = """POP|POP CLASSICS|SYNTH POP|ROCK|ROCK N ROLL|INDIE|SOUL|RNB|NEO SOUL|FUNK|DISCO|JAZZ|BLUES|GOSPEL|HIP HOP|TRAP|DRILL|LO-FI|HOUSE|UK GARAGE|TRANCE + EDM|DRUM N BASS|TECHNO|SYNTHWAVE|AMBIENT|CINEMA|DARK|GAME + ANIME|K-POP J-POP|COUNTRY|FOLK|LATIN|AFROBEATS|REGGAE|METAL|CLASSICAL|WORLD|MOOD HAPPY|MOOD PEACEFUL|MOOD ROMANTIC|MOOD HOPEFUL|MOOD TRIUMPHANT|MOOD NOSTALGIC|MOOD SAD|MOOD MYSTERY|MOOD DARK""".split('|')
lib, seen, names, dropped = collections.OrderedDict((g, []) for g in ORDER), {}, set(), collections.Counter()
def norm(ch):  # what is heard: repeated chords joined
    out = []
    for w in ch.split():
        c, _, l = w.partition(':'); l = int(l or 16)
        if out and out[-1][0] == c: out[-1][1] += l
        else: out.append([c, l])
    return ' '.join(f'{c}:{l}' for c, l in out)
def add(g, name, key, ch, by, src):
    ch = ' '.join(ch.split()); k = (g, key, norm(ch))
    if k in seen: dropped[src] += 1; return
    base, i = name, 2
    while (g, name) in names: name = f'{base} {i}'; i += 1
    seen[k] = 1; names.add((g, name)); lib[g].append((name, key, ch, by))
for f in ('base.txt', 'more.txt', 'moods.txt'):
    for line in open(top / 'presets' / f):
        line = line.strip()
        if not line or line[0] == ';': continue
        if line[0] == '[': g = line[1:line.index(']')]; g = RENAME.get(g, g); continue
        n, k, c = [x.strip() for x in line.split('|')]; add(g, n, k, c, '', f)
who = {}
for line in open(top / 'tools/artists.txt'):
    g, _, a = line.strip().partition(': ')
    for x in a.split('|'): who[x] = g
rows = [l.rstrip('\n').split('\t') for l in open(sys.argv[1])]
rows.sort(key=lambda r: (int(r[3]), r[1]))  # the biggest hits first: they give a shared loop its name
part = collections.Counter()
for a, t, y, peak, k, key, c in rows:
    if k in ('Intro', 'Outro', 'Theme') and len(set(c.split())) < 3: continue
    g = who.get(a, 'ROCK' if int(y) >= 1964 else 'POP CLASSICS'); t = t.replace('|', '/')
    if len(t) > 52: t = t[:50].rsplit(' ', 1)[0].rstrip(',') + '...'
    add(g, f'{t} ({k})', key, c, f'{a}, {y}', 'billboard')
SHOWN = {'RNB':'R&B','ROCK N ROLL':'Rock & Roll','LO-FI':'Lo-Fi','UK GARAGE':'UK Garage','TRANCE + EDM':'Trance & EDM','DRUM N BASS':'Drum & Bass','GAME + ANIME':'Game & Anime','K-POP J-POP':'K-Pop & J-Pop'}
shown = lambda g: SHOWN.get(g) or ('Mood: ' + g[5:].capitalize() if g.startswith('MOOD ') else g.title())
lib = collections.OrderedDict((shown(g), p) for g, p in lib.items())
total = sum(map(len, lib.values()))
with open(top / 'presets/library.txt', 'w') as o:
    o.write("; Progressor's presets, made by tools/build_library.py. Name | key | chords | who and when\n; Everything is written in C or Am, the key control moves it. A chord lasts a bar unless it says how many sixteenths.\n")
    for g, ps in lib.items():
        o.write(f'[{g}]\n'); [o.write(' | '.join(p if p[3] else p[:3]) + '\n') for p in ps]
data = (top / 'presets/library.txt').read_text().encode()
assert max(data) < 128, 'ASCII only'
with open(top / 'src/library_data.h', 'w') as o:
    o.write('// Made by tools/build_library.py from presets/. Do not edit.\n#pragma once\nstatic const unsigned char kLibrary[] = {')
    o.write(','.join(map(str, data))); o.write(',0};\n')
print(total, 'presets', dict(dropped)); print({g: len(p) for g, p in lib.items()})
print('unlisted artists:', sorted({r[0] for r in rows if r[0] not in who})[:200])
