#!/usr/bin/env python3
"""The progression lists of github.com/ldrolez/free-midi-chords (MIT, Ludovic Drolez) as presets. Usage: moods.py chords.py OUT.txt"""
import ast, re, sys
FLAT = ["C","Db","D","Eb","E","F","F#","G","Ab","A","Bb","B"]
DEG = {'i':0,'ii':2,'iii':4,'iv':5,'v':7,'vi':9,'vii':11}; MIN = {'i':0,'ii':2,'iii':3,'iv':5,'v':7,'vi':8,'vii':10}
tree = ast.parse(open(sys.argv[1]).read()); lists = {n.targets[0].id: ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign) and getattr(n.targets[0], 'id', '').startswith('prog_')}
SUF = {'':'','M':'','m':'m','7':'7','dom7':'7','m7':'m7','M7':'maj7','sus4':'sus4','sus2':'sus2','add9':'add9','madd9':'madd9','6':'6','m6':'m6','9':'9','m9':'m9','dim':'dim','69':'69','5':'5'}
def one(w, table, minor):
    m = re.fullmatch(r"(b|#)?([IVX]+|[ivx]+)(.*)", w)
    if not m or m[2].lower() not in table: return None
    root = table[m[2].lower()] + {'b':-1,'#':1,None:0}[m[1]]
    low = m[2].islower(); s = m[3]
    diatonic = {'7': None}
    if s == '7':   # the source writes the scale's own seventh
        s = {'i':'m7','ii':'m7' if not minor else 'm7b5','iii':'m7','iv':'m7','v':'m7','vi':'m7','vii':'m7b5'}[m[2]] if low else 'M7' if m[2] != 'V' and not (minor and m[2] == 'VII') else '7'
        k = 'm7b5' if s == 'm7b5' else SUF[s]
    elif s in SUF:
        k = SUF[s]
        if low and s in ('', '6', '9', 'add9'): k = 'm' + k
        if s == '' and low and ((minor and m[2] == 'ii') or (not minor and m[2] == 'vii')): k = 'dim'
    else: return None
    return root % 12, k
out, bad, n = {}, 0, {}
for name, minor in (('prog_maj', False), ('prog_min', True), ('prog_modal', None)):
    for line in lists[name]:
        seq, mood = line.split('='); words = [w for w in mood.split() if w not in ('New', 'Cadence')]
        table = MIN if name == 'prog_min' else DEG
        cs = [one(w, table, name == 'prog_min') for w in seq.split()]
        if None in cs or len(cs) < 3 or not words: bad += 1; continue
        am = name == 'prog_min' or (name == 'prog_modal' and any(r == 0 and k.startswith('m') and not k.startswith('maj') for r, k in cs))
        text = ' '.join(FLAT[(r + (9 if am else 0)) % 12] + k for r, k in cs)
        g = 'MOOD ' + {'Joyful':'HAPPY','Excited':'HAPPY','Playful':'HAPPY','Relaxed':'PEACEFUL','Peaceful':'PEACEFUL','Tender':'ROMANTIC','Romantic':'ROMANTIC','Nostalgic':'NOSTALGIC','Hopeful':'HOPEFUL','Spiritual':'HOPEFUL','Triumphant':'TRIUMPHANT','Empowered':'TRIUMPHANT','Rebellious':'TRIUMPHANT','Sad':'SAD','Lonely':'SAD','Anguished':'SAD','Dark':'DARK','Fearful':'DARK','Mysterious':'MYSTERY','Surprised':'MYSTERY'}[words[0]]
        label = ' '.join(words[:2]); n[label] = n.get(label, 0) + 1
        out.setdefault(g, []).append(f"{label} {n[label]} | {'Am' if am else 'C'} | {text}")
with open(sys.argv[2], 'w') as o:
    o.write("; From github.com/ldrolez/free-midi-chords, MIT License, Copyright (c) 2019 Ludovic Drolez.\n")
    for g in sorted(out): o.write(f"[{g}]\n" + '\n'.join(out[g]) + '\n')
print(sum(map(len, out.values())), 'moods', bad, 'left out')
