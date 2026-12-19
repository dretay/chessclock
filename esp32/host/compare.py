"""Two folders of the fetchers' files, the Python's and the C's: the same? (numbers to a billionth)"""
import json
import sys


def differ(a, b, at=""):
    if isinstance(a, dict) and isinstance(b, dict):
        return [d for k in sorted(a.keys() | b.keys()) for d in (differ(a[k], b[k], f"{at}.{k}") if k in a and k in b else [f"{at}.{k}: only in {'the Python' if k in a else 'the C'}"])]
    if isinstance(a, list) and isinstance(b, list):
        return ([f"{at}: {len(a)} and {len(b)} long"] if len(a) != len(b) else []) + [d for i, (x, y) in enumerate(zip(a, b)) for d in differ(x, y, f"{at}[{i}]")]
    num = (int, float)
    if isinstance(a, num) and isinstance(b, num) and not isinstance(a, bool) and not isinstance(b, bool):
        return [] if abs(a - b) < 1e-9 * max(1, abs(a)) else [f"{at}: {a} and {b}"]
    return [] if a == b and type(a) is type(b) else [f"{at}: {a!r} and {b!r}"]


bad = 0
for name in sys.argv[3:]:
    d = differ(*(json.load(open(f"{folder}/{name}")) for folder in sys.argv[1:3]))
    bad += bool(d)
    print(f"{name}: {'the same' if not d else f'{len(d)} differences'}", *d[:12], sep="\n    " if d else "")
sys.exit(bool(bad))
