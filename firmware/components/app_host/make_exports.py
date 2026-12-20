#!/usr/bin/env python3
"""Turns exports.txt into the table that apps are linked with when they are loaded."""

import sys

names = open(sys.argv[1]).read().split()
with open(sys.argv[2], "w") as out:
    out.write('#include "private/elf_symbol.h"\n')
    for i, name in enumerate(names):
        out.write(f'extern "C" char export_{i} __asm__("{name}");\n')
    out.write("extern const struct esp_elfsym app_exports[];\nconst struct esp_elfsym app_exports[] = {\n")
    for i, name in enumerate(names):
        out.write(f'    {{"{name}", &export_{i}}},\n')
    out.write("    {nullptr, nullptr},\n};\n")
