"""Build a local mount list for the retail installation used by compare.py."""
import argparse
import csv
import json
import hashlib
import zlib
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('cop', type=Path)
parser.add_argument('candidates', type=Path)
parser.add_argument('output', type=Path)
parser.add_argument('--all', action='store_true', help='Include non-navigation assets too')
args = parser.parse_args()
rows = []
with args.candidates.open(encoding='utf-8-sig') as f:
    for entry in csv.DictReader(f):
        name = entry['path']
        if not args.all and not name.endswith('/level.ai'):
            continue
        path = entry['archive']
        file = (args.cop / path).resolve()
        if not file.is_relative_to(args.cop.resolve()) or entry['packed'] != entry['bytes']:
            raise ValueError(path)
        size, offset = int(entry['bytes']), int(entry['offset'])
        if size == 0:
            continue
        with file.open('rb') as src:
            src.seek(offset)
            data = src.read(size)
        sha = hashlib.sha256(data).hexdigest()
        if len(data) != size or sha != entry['sha256']:
            raise ValueError(name)
        rows.append((path, f'{name}\t{path}\t{offset}\t{size}\t{zlib.crc32(data)}\t{sha}\n'))
if not rows:
    raise ValueError('No resources selected')
if args.output.suffix == '.inc':
    if not args.all:
        parser.error('Engine manifest requires --all')
    args.output.write_text(''.join(json.dumps(row.rstrip('\n'), ensure_ascii=False) + ',\n'
                                   for _, row in sorted(rows)), encoding='ascii')
else:
    args.output.write_text(f'{len(rows)}\n' + ''.join(r for _, r in sorted(rows)), encoding='cp1251')
print(len(rows), 'resources')
