"""Build the frozen resource pack from a prepared, reviewed game directory."""
import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_STORED

MANIFEST = Path(__file__).with_name("base.json")


def build(root, output):
    rules = json.loads(MANIFEST.read_text(encoding="utf-8-sig"))
    expected = {r["path"] for r in rules if r["path"].startswith("db/")}
    actual = {p.relative_to(root).as_posix() for p in (root / "db").rglob("*") if p.is_file()}
    if actual != expected:
        raise ValueError(f"Unexpected or missing archives: {sorted(actual ^ expected)}")
    temp = output.with_suffix(".zip.part")
    if output.exists() or temp.exists():
        raise FileExistsError("Choose a new destination")
    with ZipFile(temp, "x", compression=ZIP_STORED, allowZip64=True) as archive:
        for rule in rules:
            name = rule["path"]
            source = root / name
            if source.stat().st_size != rule["size"]:
                raise ValueError("Size mismatch: " + name)
            info = ZipInfo(name)
            info.create_system = 0
            info.external_attr = 32
            digest = hashlib.sha256()
            with source.open("rb") as data, archive.open(info, "w") as dest:
                for block in iter(lambda: data.read(1024 * 1024), b""):
                    digest.update(block)
                    dest.write(block)
            if digest.hexdigest() != rule["sha256"]:
                raise ValueError("SHA-256 mismatch: " + name)
    temp.rename(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build(args.root, args.output)
