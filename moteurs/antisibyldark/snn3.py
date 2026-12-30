#!/usr/bin/env python3
# ==============================================================================
# Adaptateur de format SNN3 -> reseau_tom.bin (format interne AntiSybilDark).
#
# SNN3 = version 3 du format de réseau de la famille Sybil (le dépôt de
# référence embarque « SYBIL-NNUE-TXT 2 » : sections H / QA / QB / W1 / B1 /
# W2 / B2). Deux variantes acceptées :
#
#   - texte  : en-tête « SYBIL-NNUE-TXT 3 » (ou « SNN3-TXT 3 ») puis les
#              sections « <NOM> <compte> » suivies de <compte> entiers ;
#   - binaire : magic « SNN3 » (4 octets) puis int32 H, int32 NF, int32 OB,
#              puis les mêmes sections en int32 little-endian bruts.
#
# Contrat attendu côté moteur AntiSybilDark (reseau_tom.bin) :
#   NF = 3072 (768 x 4 seaux de roi), H = 256, OB = 8 ;
#   w1[NF*H] int16, b1[H] int16, w2[OB*2*H] int16, b2[OB] int16,
#   concaténés en little-endian (taille totale 1 581 584 octets).
# Si le SNN3 fourni a un H différent de 256, ce script l'indique et recopie
# tel quel uniquement si H == 256 (sinon il faut un réentraînement/reshape).
#
# Usage : python snn3.py <fichier.snn3> <sortie.bin>
# ==============================================================================
import sys, struct
import numpy as np

NF = 3072
H = 256
OB = 8

def parse_txt(path):
    sections = {}
    cur = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            parts = line.split()
            if len(parts) == 2 and parts[0].isalpha() and parts[1].isdigit() and cur is None:
                cur = parts[0]
                sections[cur] = []
                continue
            if cur is not None:
                sections[cur].extend(int(x) for x in parts)
    return sections

def parse_bin(path):
    d = open(path, "rb").read()
    assert d[:4] == b"SNN3", "magic SNN3 absente"
    h, nf, ob = struct.unpack("<3i", d[4:16])
    off = 16
    sections = {}
    for name, cnt in (("H", 1), ("QA", 1), ("QB", 1),
                     ("W1", nf * h), ("B1", h), ("W2", ob * 2 * h), ("B2", ob)):
        vals = struct.unpack("<%di" % cnt, d[off:off + 4 * cnt])
        sections[name] = list(vals)
        off += 4 * cnt
    return sections

def to_bin(sections, out):
    h = sections["H"][0] if "H" in sections and len(sections["H"]) == 1 else None
    w1 = np.array(sections["W1"], dtype=np.int64)
    b1 = np.array(sections["B1"], dtype=np.int64)
    w2 = np.array(sections["W2"], dtype=np.int64)
    b2 = np.array(sections["B2"], dtype=np.int64)
    if h is not None and h != H:
        raise SystemExit(f"H={h} != {H} attendu par le moteur : reshape nécessaire (non supporté tel quel)")
    assert len(w1) == NF * H, f"W1: {len(w1)} valeurs, attendu {NF*H}"
    assert len(b1) == H and len(w2) == OB * 2 * H and len(b2) == OB
    q = lambda a, lo, hi: np.clip(np.rint(a), lo, hi).astype("<i2")
    with open(out, "wb") as f:
        f.write(q(w1, -16384, 16383).tobytes())
        f.write(q(b1, -16384, 16383).tobytes())
        f.write(q(w2, -1024, 3071).tobytes())     # plage SWAR 12 bits +1024
        f.write(q(b2, -32768, 32767).tobytes())
    print("écrit", out, "(", NF * H, "+", H, "+", OB * 2 * H, "+", OB, "int16 )")

def main():
    src, out = sys.argv[1], sys.argv[2]
    head = open(src, "rb").read(16)
    if head[:4] == b"SNN3":
        sections = parse_bin(src)
    else:
        sections = parse_txt(src)
    to_bin(sections, out)

if __name__ == "__main__":
    main()
