"""Check section extents, the initial stack and Ethernet DMA reservation."""
import re
import sys
from pathlib import Path

path = Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
start, end = 0x20020000, 0x2007c000


def require(condition, message):
    if not condition:
        raise SystemExit(f"FAIL {path}: {message}")


ram = re.search(r"^RAM\s+(0x[\da-f]+)\s+(0x[\da-f]+)", text, re.M)
require(ram and (int(ram[1], 16), int(ram[2], 16)) == (start, end - start), "incorrect SRAM1 region")
for name in (".data", ".bss", ".eth_dma", "._user_heap_stack"):
    section = re.search(r"^" + re.escape(name) + r"\s+(0x[\da-f]+)\s+(0x[\da-f]+)", text, re.M)
    if section is None:
        raise SystemExit(f"FAIL {path}: missing {name}")
    address, size = (int(value, 16) for value in section.groups())
    require(start <= address < end and address + size <= end, f"{name} extends outside SRAM1")
    if name == ".eth_dma":
        require(address % 4 == 0 and size >= 8 * (1536 + 16), "missing or misaligned DMA buffers/descriptors")
stack = re.search(r"^\s+(0x[\da-f]+)\s+_estack\s*=", text, re.M)
require(stack and int(stack[1], 16) == end, "initial stack not at top of SRAM1")
print(f"PASS {path}: data, BSS, Ethernet DMA, heap and stack fit in SRAM1")
