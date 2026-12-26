"""Merge a new mined corpus into a base one (new sources only, ids prefixed)."""
import json, shutil, sys
from pathlib import Path
base, new, out, prefix = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4]
if out.exists(): raise SystemExit('output exists')
ma = json.loads((base/'manifest.json').read_text('utf-8')); mb = json.loads((new/'manifest.json').read_text('utf-8'))
shutil.copytree(base, out)
seen = {s['file']: s for s in ma['sources']}
for s in mb['sources']:
    if s['file'] in seen:  # same source and ranges: add only new train hard windows
        have = {(r['source'], r['start_sample']) for r in ma['records']}
        for r in mb['records']:
            if r['source'] == s['file'] and r['split'] == 'train' and r['kind'] == 'hard' and (r['source'], r['start_sample']) not in have:
                r = dict(r); r['group'] = f'mined:{seen[s["file"]]["id"]}:train'; nf = Path('train')/(prefix + Path(r['file']).name); shutil.copy(new/r['file'], out/nf); r['file'] = nf.as_posix(); ma['records'].append(r)
        continue
    old, s['id'] = s['id'], prefix + s['id']; ma['sources'].append(s)
    for r in mb['records']:
        if r['source'] != s['file']: continue
        r = dict(r); r['group'] = f'mined:{s["id"]}:{r["split"]}'
        nf = Path(r['split'])/(prefix + Path(r['file']).name); shutil.copy(new/r['file'], out/nf); r['file'] = nf.as_posix(); ma['records'].append(r)
(out/'manifest.json').write_text(json.dumps(ma, indent=2), 'utf-8')
