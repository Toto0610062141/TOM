#!/usr/bin/env python3
"""Génère selfhost/runtime_text.tom depuis runtime/tom_runtime.h.

Le module généré expose `runtime_header() -> String`, qui rend le texte
exact de l'en-tête runtime C (octet pour octet, LF final compris), afin
que le backend C11 de tomc-sh embarque le même runtime que le
bootstrap. Ne jamais éditer le fichier produit à la main : relancer ce
script après toute modification de runtime/tom_runtime.h.

Échappements TOM utilisés (spec/grammar.ebnf, OD-022) : \\, \" et \t ;
les autres octets, UTF-8 compris, sont émis tels quels.
"""

import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "runtime" / "tom_runtime.h"
DST = ROOT / "selfhost" / "runtime_text.tom"


def tom_escape(line: str) -> str:
    out = []
    for ch in line:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\t":
            out.append("\\t")
        else:
            out.append(ch)
    return "".join(out)


def main() -> int:
    text = SRC.read_text(encoding="utf-8")
    if "\r" in text:
        print("gen_runtime_text: CR présent dans tom_runtime.h", file=sys.stderr)
        return 1
    lines = text.split("\n")
    trailing_nl = lines and lines[-1] == ""
    if trailing_nl:
        lines = lines[:-1]
    parts = []
    parts.append("# GÉNÉRÉ par scripts/gen_runtime_text.py depuis")
    parts.append("# runtime/tom_runtime.h — ne pas éditer à la main.")
    parts.append("")
    parts.append("pub def runtime_header() -> String:")
    parts.append("    let mut lignes: Array[String] = []")
    for line in lines:
        parts.append(f'    lignes = array_push[String](lignes, "{tom_escape(line)}")')
    parts.append('    let mut r = ""')
    parts.append("    let mut i = 0")
    parts.append("    while i < array_len[String](lignes):")
    parts.append('        r = concat(r, lignes[i])')
    parts.append('        r = concat(r, "\\n")')
    parts.append("        i += 1")
    parts.append("    return r")
    parts.append("")
    DST.write_text("\n".join(parts), encoding="utf-8")
    print(f"gen_runtime_text: {DST} ({len(lines)} lignes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
