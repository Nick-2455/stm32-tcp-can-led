"""Run each raw-TCP scenario in a fresh process, without a network."""
import subprocess
import sys

CASES = ["exchange", "stream", "malformed", "sequence", "debounce",
         "reconnect", "timeout", "send", "close", "lifecycle", "can"]
failures = 0
for name in CASES:
    result = subprocess.run([sys.argv[1], name], capture_output=True, text=True, timeout=2)
    expected = f"PASS {name}\n"
    if result.returncode != 0 or result.stdout != expected or result.stderr:
        print(f"FAIL {name}: exit={result.returncode}, stdout={result.stdout!r}, stderr={result.stderr!r}", file=sys.stderr)
        failures += 1
    else:
        print(result.stdout, end="")
print(f"{len(CASES) - failures}/{len(CASES)} TCP scenarios passed", flush=True)
raise SystemExit(bool(failures))
