"""Git and version helpers for binary releases."""
import re
import subprocess

def git(*args):
    return subprocess.check_output(["git", *args])

def version(s):
    if not re.fullmatch(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)", s):
        raise ValueError("Expected major.minor.patch")
    return tuple(map(int, s.split(".")))
