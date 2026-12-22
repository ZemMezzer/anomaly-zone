"""Build a fresh db tree for the exact CoP resource table compiled into the engine."""
import argparse
import csv
import json
import shutil
import subprocess
import tempfile
from collections import defaultdict, Counter
from pathlib import Path
from compare import compare, index

repo = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
for field in ('cop', 'source', 'output', 'tools'):
    parser.add_argument(field, type=lambda s: Path(s).resolve())
args = parser.parse_args()
source, output, tools = args.source, args.output, args.tools
if output.exists() or output.is_relative_to(source) or output.is_relative_to(args.cop):
    parser.error('Choose a new directory outside both installations')

expected = {}
for line in (repo/'src/xrCore/CopResources.inc').read_text('ascii').splitlines():
    name, archive, offset, size, crc, sha = json.loads(line.rstrip(',')).split(chr(9))
    expected[name] = (archive, int(offset), int(size), sha)
if not expected:
    raise ValueError('Empty mount table')

with tempfile.TemporaryDirectory() as folder:
    work = Path(folder)
    compare(args.cop, source, work, tools, repo)
    with (work/'candidates.csv').open(encoding='utf-8-sig') as f:
        actual = {r['path']: (r['archive'], int(r['offset']), int(r['bytes']), r['sha256'])
                  for r in csv.DictReader(f) if r['packed'] == r['bytes']}
    if actual != expected:
        raise ValueError('Archive audit differs from engine manifest. Check both builds before packaging.')
    exe = tools/'CopIndex.exe'
    before = index(source, ['db'], exe)
    remove = defaultdict(list)
    for name in expected:
        if len(set(before[name])) != 1:
            raise ValueError('Ambiguous removal: ' + name)
        remove[before[name][0][0]].append(name)
    retained = {row[0] for name, rows in before.items() if name not in expected for row in rows}
    output.mkdir(parents=True)
    saved = 0
    for file in (source/'db').rglob('*'):
        relative = file.relative_to(source)
        target = output/relative
        if file.is_dir():
            target.mkdir(parents=True, exist_ok=True)
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        names = remove.get(relative.as_posix())
        if names and relative.as_posix() not in retained:
            saved += file.stat().st_size
            continue
        if names:
            plan = work/'remove.txt'
            plan.write_text(chr(10).join(names), encoding='utf-8')
            subprocess.run([exe, '--rebuild', file, target, plan], check=True)
            saved += file.stat().st_size - target.stat().st_size
        else:
            shutil.copy2(file, target)
    after = index(output, ['db'], exe)
    def inventory(rows):
        return Counter((name, arc, size, packed, crc)
                       for name, records in rows.items()
                       for arc, size, packed, _, crc in records)
    for name in expected:
        del before[name]
    if inventory(before) != inventory(after):
        raise ValueError('Unexpected changes to the retained directory')
    print(len(expected), 'removed from', len(remove), 'archives, bytes saved:', saved)
