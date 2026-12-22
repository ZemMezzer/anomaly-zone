import argparse
import csv
import re
import json
import subprocess
import ctypes
import hashlib
from collections import Counter, defaultdict
from contextlib import ExitStack
from pathlib import Path

def index(root, folders, exe):
    files = sorted((f for d in folders for f in (root/d).rglob('*')
                    if f.is_file() and re.fullmatch(r'.+\.db\d*', f.name, re.I)),
                   key=lambda f: f.as_posix().lower())
    if not files:
        raise ValueError(f'No archives under {root}')
    rows = defaultdict(list)
    data = subprocess.check_output([exe, *files]).decode('utf-8')
    for line in data.split('\n'):
        line = line.rstrip('\r')
        if not line:
            continue
        if line.startswith('@') and '\t' not in line:
            archive = Path(line[1:]).relative_to(root).as_posix()
            continue
        name, *values = line.split('\t')
        rows[name.lower()].append((archive, *map(int, values)))
    print(root.name, len(files), 'archives', sum(f.stat().st_size for f in files), 'bytes',
          len(rows), 'paths', sum(map(len, rows.values())), 'entries')
    return rows


def exclusions(repo):
    # Mirror the loose-file destinations in tools/updater/full.py.
    paths = subprocess.check_output(['git', '-C', repo, 'ls-tree', '-rz', '--name-only', 'HEAD',
                                     'gamedata/', 'client/gamedata/', 'xrRazom/gamedata/'])
    excluded = {}
    for path in paths.decode('utf-8').split('\0'):
        if not path:
            continue
        name = path.split('gamedata/', 1)[1].lower()
        if path.startswith('xrRazom/gamedata/scripts/'):
            name = 'scripts/' + name.split('/')[-1]
        if name not in ('configs/localization.ltx', 'configs/axr_options.ltx'):
            excluded[name] = 'overlay'
    rules = subprocess.check_output(['git', '-C', repo, 'show', 'HEAD:tools/updater/archives.json'])
    for rule in json.loads(rules):
        for name in rule['remove']:
            excluded[name.lower()] = 'removed'
    return excluded


def compare(cop, anomaly, output, tools, repo):
    excluded = exclusions(repo)
    selection = Counter()
    blocks = {}
    original = index(cop, ['resources', 'levels', 'localization', 'patches', 'mp'], tools/'CopIndex.exe')
    mod = index(anomaly, ['db'], tools/'CopIndex.exe')
    decode = ctypes.CDLL(str(tools/'decoder.dll')).lzo1x_decompress_dict_safe
    decode.argtypes = (ctypes.c_char_p, ctypes.c_size_t, ctypes.c_void_p, ctypes.POINTER(ctypes.c_size_t),
                       ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t)
    decode.restype = ctypes.c_int
    output.mkdir(exist_ok=True, parents=True)
    counts, sizes = Counter(), Counter()
    handles = {}
    with ExitStack() as stack:
        def digest(root, row):
            archive, size, packed, offset, _ = row
            path = root/archive
            if path not in handles:
                handles[path] = stack.enter_context(path.open('rb'))
            src = handles[path]
            src.seek(offset)
            if max(size, packed) > 512*1024*1024:
                raise ValueError('Block too large: ' + archive)
            data = src.read(packed)
            if len(data) != packed:
                raise ValueError('Truncated block: ' + archive)
            if packed != size:
                buffer = ctypes.create_string_buffer(size)
                length = ctypes.c_size_t(size)
                result = decode(data, packed, buffer, ctypes.byref(length), None, None, 0)
                if result or length.value != size:
                    raise ValueError(f'LZO failure: {archive} at {offset}')
                data = buffer
            return hashlib.sha256(data).hexdigest()

        def csv_file(name, header):
            f = stack.enter_context((output/name).open('w', newline='', encoding='utf-8-sig'))
            writer = csv.writer(f)
            writer.writerow(header)
            return writer

        report = csv_file('paths.csv', ['path','status','cop_archive','anomaly_archive','cop_bytes',
                                        'anomaly_bytes','anomaly_stored','equal_sha256','selection'])
        candidates = csv_file('candidates.csv', ['path', 'archive', 'offset', 'packed', 'bytes', 'sha256'])
        duplicates = csv_file('duplicates.csv', ['game','path','archive','bytes','packed','offset','crc32'])
        for game, records in [('cop', original), ('anomaly', mod)]:
            for key, rows in records.items():
                if len(rows) > 1:
                    for row in rows:
                        duplicates.writerow([game, key, *row])
        priority = {'resources':0, 'levels':0, 'mp':0, 'localization':1, 'patches':2}
        for name in sorted(original.keys() | mod.keys()):
            a = sorted(original.get(name, []), key=lambda r: priority[r[0].split('/')[0]], reverse=True)
            b = list(dict.fromkeys(mod.get(name, [])))
            if len(b) > 1:
                raise ValueError('Ambiguous Anomaly entry: ' + name)
            sha = ''
            if not a:
                status = 'anomaly_only'
            elif not b:
                status = 'cop_only'
            elif a[0][1] != b[0][1]:
                status = 'changed'
            else:
                one = digest(cop, a[0])
                two = digest(anomaly, b[0])
                status = 'identical' if one == two else 'changed'
                if one == two:
                    sha = one
            category = name.split('/')[0] if '/' in name else 'root'
            counts[category, status] += 1
            sizes[category, status] += b[0][2] if b else 0
            decision = ''
            if status == 'identical':
                decision = excluded.get(name, 'ambiguous' if len(a) > 1 else 'candidate')
                selection[decision] += 1
                if decision == 'candidate':
                    archive, size, packed, offset, _ = a[0]
                    candidates.writerow([name, archive, offset, packed, size, sha])
                    blocks[b[0][0], b[0][3]] = b[0][2]
            report.writerow([name, status, a[0][0] if a else '', b[0][0] if b else '',
                             a[0][1] if a else '', b[0][1] if b else '', b[0][2] if b else '', sha, decision])
        print(selection, 'distinct candidate payload bytes in Anomaly:', sum(blocks.values()))
        columns = ['identical','changed','anomaly_only','cop_only']
        summary = csv_file('summary.csv', ['category', *columns, 'identical_anomaly_stored'])
        for group in sorted({k[0] for k in counts}):
            summary.writerow([group, *(counts[group,s] for s in columns), sizes[group,'identical']])
        for s in columns:
            print(s, sum(n for (_,k), n in counts.items() if k == s),
                  sum(n for (_,k), n in sizes.items() if k == s))

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Compare mounted X-Ray archive paths without extracting game assets.')
    for key in ('cop', 'anomaly', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument('--tools', type=Path, required=True)
    args = parser.parse_args()
    compare(args.cop.resolve(), args.anomaly.resolve(), args.output, args.tools.resolve(), args.repo.resolve())
