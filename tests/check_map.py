"""Check that the linker map keeps CPU data in SRAM1 and the ETH descriptors in the MPU region."""
import re
import sys
from pathlib import Path

path = Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
SRAM1 = (0x20020000, 0x2007C000)
DESCRIPTORS = (0x2007C000, 0x2007C400)  # MPU region 1 in MPU_Config(): 1 KB device memory


def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL {path}: {message}")


def section(name):
    match = re.search(r"^" + re.escape(name) + r"\s+(0x[\da-f]+)\s+(0x[\da-f]+)", text, re.M)
    require(match, f"missing {name}")
    return int(match[1], 16), int(match[2], 16)


for name in (".data", ".bss", "._user_heap_stack"):
    address, size = section(name)
    require(SRAM1[0] <= address and address + size <= SRAM1[1], f"{name} extends outside SRAM1")
for name in (".RxDecripSection", ".TxDecripSection"):
    address, size = section(name)
    require(size > 0 and DESCRIPTORS[0] <= address and address + size <= DESCRIPTORS[1],
            f"{name} is outside the 1 KB MPU descriptor region")
stack = re.search(r"^\s+(0x[\da-f]+)\s+_estack\s*=", text, re.M)
require(stack and int(stack[1], 16) == SRAM1[1], "initial stack not at the top of SRAM1")
print(f"PASS {path}: data, BSS, heap and stack in SRAM1; ETH descriptors in the MPU region")
