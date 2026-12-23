"""Compare student replay output with fixtures. No scheduling implementation here."""
import argparse
import subprocess
import sys
from pathlib import Path
from itertools import zip_longest

ROOT = Path(__file__).resolve().parent

def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("program", type=Path)
    cli.add_argument("week", type=int, choices=(3, 4, 5))
    args = cli.parse_args()
    exe = args.program.resolve()
    if not exe.is_file():
        cli.error(f"Missing executable: {exe}")
    files = sorted(f for f in (ROOT / "cases").glob("*.in") if int(f.name[:2]) <= args.week)
    if not files:
        cli.error("No input files")
    failures = 0
    for source in files:
        ref = (ROOT / "expected" / (source.stem + ".out")).read_text(encoding="utf-8")
        try:
            run = subprocess.run([str(exe)], input=source.read_bytes(), timeout=5,
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        except (subprocess.TimeoutExpired, OSError) as exc:
            print("FAIL", source.stem, str(exc))
            failures += 1
            continue
        if run.returncode:
            print("FAIL", source.stem, "exit", run.returncode, run.stderr[:300].decode(errors="replace"))
            failures += 1
            continue
        actual = run.stdout.decode(errors="replace")
        for n, (a, b) in enumerate(zip_longest(ref.splitlines(), actual.splitlines()), 1):
            if a is None or b is None or a.split() != b.split():
                print(f"FAIL {source.stem} line {n}: want {a!r}, got {b!r}")
                failures += 1
                break
        else:
            print("PASS", source.stem)
    print(f"{len(files)-failures}/{len(files)} passed")
    return int(failures != 0)

if __name__ == "__main__":
    sys.exit(main())
