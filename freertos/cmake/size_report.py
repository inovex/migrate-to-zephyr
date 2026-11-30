#!/usr/bin/env python3
"""
RAM/ROM usage report per source file and symbol, in the style of Zephyr's
`ram_report` / `rom_report` (scripts/footprint/size_report).

Standard library only: symbols, sizes and source locations come from the
toolchain's `nm -S -l` (DWARF line info), the section layout from
`readelf -S`. Called by the `ram_report` / `rom_report` build targets (see
bsp/nucleo_g474re/board.cmake), or directly:

    size_report.py --nm arm-none-eabi-nm --readelf arm-none-eabi-readelf \\
                   --root <workspace> {ram,rom} <app>.elf

Classification as in Zephyr for an XIP image:
  ROM: allocated sections with contents (.isr_vector, .text, .rodata, ...)
       plus initialised data (.data is stored in flash and copied to RAM)
  RAM: writable allocated sections (.data, .bss, heap/stack reservation)

Symbols are grouped by source path relative to --root; symbols without
line info go to "(no paths)", sources outside --root (newlib, libgcc) to
"(external)", and section bytes not covered by any symbol (padding,
alignment, sizeless symbols, the heap/stack reservation) to "(hidden)",
per section.
"""
import argparse
import os
import re
import subprocess
import sys

SECTION_RE = re.compile(r"^\s*\[\s*\d+\]\s+(.*)$")


class Node:
    def __init__(self, name, kind="dir"):
        self.name = name
        self.kind = kind  # "dir", "file", "sym" or "group" (special top-level node)
        self.children = {}
        self.size = 0
        self.addr = None  # leaves (symbols) only
        self.section = None

    def child(self, name, kind="dir"):
        if name not in self.children:
            self.children[name] = Node(name, kind)
        return self.children[name]

    def compress(self):
        """Merge chains of single-child directories: a/b/c instead of a -> b -> c."""
        for kid in self.children.values():
            while (kid.kind == "dir" and len(kid.children) == 1
                   and next(iter(kid.children.values())).kind == "dir"):
                grandkid = next(iter(kid.children.values()))
                kid.name = kid.name.rstrip("/") + "/" + grandkid.name
                kid.children = grandkid.children
            kid.compress()


def run(cmd):
    try:
        return subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        sys.exit(f"size_report: {' '.join(cmd)}: {e}")


def read_sections(readelf, elf):
    """Allocated sections as (name, start, size, in_ram, in_rom)."""
    sections = []
    for line in run([readelf, "-S", "-W", elf]).splitlines():
        m = SECTION_RE.match(line)
        if not m:
            continue
        fields = m.group(1).split()
        # Name Type Addr Off Size ES [Flg] Lk Inf Al  (Flg may be empty)
        if len(fields) < 9 or fields[1] == "NULL":
            continue
        name, sh_type, addr, size = fields[0], fields[1], int(fields[2], 16), int(fields[4], 16)
        flags = fields[6] if len(fields) == 10 else ""
        if "A" not in flags or size == 0:
            continue
        nobits = sh_type == "NOBITS"
        writable = "W" in flags
        sections.append((name, addr, size, writable, not nobits))
    return sections


def read_symbols(nm, elf):
    """Sized symbols as (addr, size, type, name, path or None), aliases removed."""
    by_addr = {}
    for line in run([nm, "-S", "-l", "--defined-only", elf]).splitlines():
        loc = None
        if "\t" in line:
            line, loc = line.split("\t", 1)
        fields = line.split()
        if len(fields) != 4:
            continue  # no size
        addr, size, sym_type, name = int(fields[0], 16), int(fields[1], 16), fields[2], fields[3]
        if size == 0:
            continue
        path = os.path.normpath(loc.rsplit(":", 1)[0]) if loc else None
        sym = (addr, size, sym_type, name, path)
        # Weak aliases (e.g. all IRQ handlers -> Default_Handler) share
        # address and size: count once, prefer the strong, global name.
        key = (addr, size)
        prev = by_addr.get(key)
        if prev is None or rank(sym) < rank(prev):
            by_addr[key] = sym
    return list(by_addr.values())


def rank(sym):
    sym_type, name = sym[2], sym[3]
    return (sym_type in "Ww", sym_type.islower(), name)


def build_tree(report, sections, symbols, root_dir):
    if report == "rom":
        selected = [s for s in sections if s[4]]  # contents stored in flash
    else:
        selected = [s for s in sections if s[3]]  # writable

    root = Node("Root")
    root.size = sum(s[2] for s in selected)

    covered = {s[0]: 0 for s in selected}
    for addr, size, _, name, path in symbols:
        section = next((s for s in selected if s[1] <= addr < s[1] + s[2]), None)
        if section is None:
            continue
        covered[section[0]] += size
        if path is None:
            node = root.child("(no paths)", "group")
            parts = []
        elif inside(path, root_dir):
            node = root
            parts = os.path.relpath(path, root_dir).split(os.sep)
        else:
            node = root.child("(external)", "group")
            parts = path.strip(os.sep).split(os.sep)
            parts[0] = os.sep + parts[0]

        if node is not root:
            node.size += size
        for i, part in enumerate(parts):
            node = node.child(part, "file" if i == len(parts) - 1 else "dir")
            node.size += size
        leaf = node.child(name, "sym")
        leaf.size += size
        leaf.addr = addr
        leaf.section = section[0]

    # Bytes not covered by symbols, per section (e.g. the linker script's
    # heap/stack reservation, alignment padding).
    for name, start, size, _, _ in selected:
        if size > covered[name]:
            hidden = root.child("(hidden)", "group")
            hidden.size += size - covered[name]
            leaf = hidden.child(name, "sym")
            leaf.size = size - covered[name]
            leaf.addr = start
            leaf.section = name
    root.compress()
    return root


def inside(path, root_dir):
    return os.path.commonpath([path, root_dir]) == root_dir


def print_tree(root, depth):
    rows = []

    def walk(node, prefix, child_prefix, level):
        rows.append((prefix + node.name, node))
        if level >= depth:
            return
        kids = sorted(node.children.values(), key=lambda n: n.name)
        for i, kid in enumerate(kids):
            last = i == len(kids) - 1
            walk(kid, child_prefix + ("└── " if last else "├── "),
                 child_prefix + ("    " if last else "│   "), level + 1)

    walk(root, "", "", 0)
    width = max(len(r[0]) for r in rows) + 2
    header = f"{'Path':<{width}}{'Size':>8} {'%':>7}  {'Address':<10} Section"
    print(header)
    print("=" * (len(header) + 10))
    for label, node in rows:
        pct = 100.0 * node.size / root.size if root.size else 0.0
        addr = f"0x{node.addr:08x}" if node.addr is not None else "-"
        sec = node.section or ""
        print(f"{label:<{width}}{node.size:>8} {pct:>6.2f}%  {addr:<10} {sec}")
    print("=" * (len(header) + 10))
    print(f"{'':<{width}}{root.size:>8}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--nm", default="arm-none-eabi-nm")
    parser.add_argument("--readelf", default="arm-none-eabi-readelf")
    parser.add_argument("--root", default=os.getcwd(), help="workspace root for relative paths")
    parser.add_argument("-d", "--depth", type=int, default=99, help="tree depth to print")
    parser.add_argument("report", choices=["ram", "rom"])
    parser.add_argument("elf")
    args = parser.parse_args()

    root_dir = os.path.realpath(args.root)
    sections = read_sections(args.readelf, args.elf)
    symbols = read_symbols(args.nm, args.elf)
    print_tree(build_tree(args.report, sections, symbols, root_dir), args.depth)


if __name__ == "__main__":
    main()
