#!/usr/bin/env python3
"""generer_msl.py — Générateur déterministe de la brique ZeroKit MSL en TOM pur.

Extrait de la référence ZeroKit en lecture seule (commit épinglé) :
  - les quatre raw strings Swift #\"\"\"...\"\"\"# de ZeroKitShaders.swift
    (sharedHeaderAndMath, sharedCorePasses, uiSolidFragmentSource, coreBody) ;
  - les trois payloads Base64 des metallib précompilées de
    ZeroKitCompiledShaders.swift (macOS, iOS Simulator, iOS),
puis vérifie longueurs et hash (FNV-1a 64 bits réimplémenté ici, SHA-256 via
hashlib) contre les faits établis, et émet les modules TOM :
  - msl_source.tom    : les quatre blocs + source_msl() (composition) ;
  - msl_payloads.tom  : les trois Base64 canoniques (sans LF) ;
  - msl_data.tom      : helpers TOM pur (FNV-1a wrapping, Base64 rapide,
                        points d'entrée) + métadonnées de référence.

Contraintes respectées à l'émission :
  - littéraux chunkés <= 12000 octets UTF-8 (choix prudent validé avec
    tomc 2.0.0 / LLVM 18, qui avorte sur de très grands littéraux) ;
    frontières entre caractères (jamais au milieu d'une séquence UTF-8 ni
    d'un échappement) ;
    chunks Base64 multiples de 4 ;
  - concat à exactement 2 arguments, getters qui concatènent les chunks ;
  - aucun timestamp ni chemin absolu dans les fichiers générés ;
  - Python stdlib uniquement, sortie déterministe (deux générations dans des
    répertoires différents produisent des octets identiques).

Usage :
  python3 generer_msl.py --reference DIR --out DIR [--check]

  --reference DIR   checkout Git ZeroKit au commit épinglé (défaut :
                    /tmp/ZeroKit-reference) ; toute vérification Git impossible
                    ou tout HEAD différent fait échouer la génération
  --out DIR         répertoire de sortie des trois modules TOM
  --check           ne rien écrire : régénère en mémoire et compare aux
                    fichiers existants de --out (code 1 si différence)
"""

import argparse
import base64
import hashlib
import os
import subprocess
import sys

# ---------------------------------------------------------------------------
# Faits établis (oracles durs, issus de l'exploration de la référence épinglée)
# ---------------------------------------------------------------------------

COMMIT_REFERENCE = "d1960d9f5560425f554ef22cd322b2258c946773"

FICHIER_SHADERS = "Sources/ZeroKitCore/Shaders/ZeroKitShaders.swift"
FICHIER_COMPILED = "Sources/ZeroKitCore/Shaders/ZeroKitCompiledShaders.swift"

BLOCS = [
    ("sharedHeaderAndMath", "shared_header_and_math", "bloc_header"),
    ("sharedCorePasses", "shared_core_passes", "bloc_passes"),
    ("uiSolidFragmentSource", "ui_solid_fragment_source", "bloc_uisolid"),
    ("coreBody", "core_body", "bloc_corebody"),
]

SOURCE_OCTETS = 154150
SOURCE_CARACTERES = 154142
SOURCE_FNV = 0x1BCB7617074A86E8
SOURCE_SHA256 = "30f5032a726573891209482ab633c38cf96cd8f663d254afa1e8634b520f405b"
SOURCE_VERTEX = 5
SOURCE_FRAGMENT = 11
# Les 4 caractères non ASCII du source : « — » (U+2014) x3 et « ≈ » (U+2248) x1,
# soit 12 octets >= 0x80 en UTF-8.
SOURCE_NON_ASCII = {"—": 3, "≈": 1}
SOURCE_OCTETS_NON_ASCII = 12

# Plateforme -> (byteCount, longueur Base64, FNV-1a du décodé)
PAYLOADS = [
    ("macos", "macOS", 164890, 219856, 0x8C9A2C617FF9FF24),
    ("ios_sim", "iOS Simulator", 170122, 226832, 0x6D174555A29A581D),
    ("ios", "iOS", 169706, 226276, 0xA25B3301F087FED4),
]

# SHA-256 attendus, calculés indépendamment par extraction regex de la
# référence épinglée. Ils figent le contenu, pas seulement sa longueur/FNV.
BLOCS_SHA256 = {
    "bloc_header": "67c849334a6d20999c8e32b460ccc62f369219e1be486a631d9ce615458ad51a",
    "bloc_passes": "4317ed24f6c276a09bc2d15081039184b32f87ffcef4ce1b6c8eb7ca2acac50e",
    "bloc_uisolid": "f75cdba5d341437eb5a7158e4d65341b6d1412cb9fcb71cc259119a5f6b600d5",
    "bloc_corebody": "cb4c609b1dbf59db7aa7e3cd6623ff1944e1d6ffeb2d41195965aab56c965f43",
}
PAYLOADS_SHA256 = {
    "macos": "6b5592ce1fa5641a8da6d1859dbe491ca4080a6bb9e3a31371e9c6c83ba47a5d",
    "ios_sim": "ca26dde127e35b1e819738b77d72fefc583b4aa90865af8717f692cf7258feb7",
    "ios": "063e8deb3efe94195188d175cb2a1a2d8891c8ddc74256d3f7df889d3ba79031",
}

SOURCE_HASH_COMPILED = 0x1BCB7617074A86E8  # sourceHash commun du fichier compilé

CHUNK_OCTETS = 12000  # budget par littéral (octets UTF-8 de la forme échappée)


class Echec(Exception):
    """Erreur de génération : fait établi non vérifié ou référence inattendue."""


def fnv1a64(data: bytes) -> int:
    """FNV-1a 64 bits, réimplémenté ici (indépendant de l'implémentation TOM)."""
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def exiger(cond: bool, msg: str) -> None:
    if not cond:
        raise Echec(msg)


# ---------------------------------------------------------------------------
# Extraction (binaire : les octets sont la vérité, l'UTF-8 est vérifié)
# ---------------------------------------------------------------------------

def lire_binaire(path: str) -> bytes:
    with open(path, "rb") as f:
        return f.read()


def verifier_commit(reference: str) -> None:
    """Exige un checkout Git dont le HEAD est exactement le commit épinglé.

    Un `.git` fichier (worktree) est accepté. Toute erreur Git, absence de
    checkout ou HEAD différent est un échec explicite : le garde-fou ne doit
    jamais laisser générer des données étiquetées avec un commit non vérifié.
    """
    try:
        r = subprocess.run(
            ["git", "-C", reference, "rev-parse", "HEAD"],
            capture_output=True, text=True, timeout=30,
        )
    except (OSError, subprocess.SubprocessError) as e:
        raise Echec(f"impossible de vérifier le commit de {reference}: {e}") from e
    exiger(r.returncode == 0,
           f"{reference} n'est pas un checkout Git lisible : {r.stderr.strip()}")
    obtenu = r.stdout.strip()
    exiger(obtenu == COMMIT_REFERENCE,
           f"commit de référence {obtenu} != {COMMIT_REFERENCE} épinglé")


def extraire_blocs_shaders(octets: bytes) -> list[bytes]:
    """Extrait les 4 raw strings Swift de ZeroKitShaders.swift.

    Délimitateurs : ouverture #\"\"\" en fin de ligne de déclaration, fermeture
    \"\"\"# sur sa propre ligne. Sémantique Swift multi-lignes : le contenu
    commence à la ligne suivant l'ouverture et se termine à la ligne précédant
    la fermeture ; le LF précédant le délimiteur de fermeture n'appartient PAS
    à la chaîne. Extraction strictement binaire (découpage sur LF), UTF-8
    vérifié ensuite.
    """
    exiger(b"\r" not in octets, "ZeroKitShaders.swift contient un CR inattendu")
    lignes = octets.split(b"\n")
    ouvertures = [i for i, l in enumerate(lignes) if b'#"""' in l]
    fermetures = [i for i, l in enumerate(lignes) if l.strip() == b'"""#']
    exiger(len(ouvertures) == 4, f"{len(ouvertures)} ouvertures #\"\"\" au lieu de 4")
    exiger(len(fermetures) == 4, f"{len(fermetures)} fermetures \"\"\"# au lieu de 4")
    blocs = []
    for k, (nom_swift, _, _) in enumerate(BLOCS):
        o, f = ouvertures[k], fermetures[k]
        exiger(o < f, f"bloc {nom_swift} : ouverture après fermeture")
        # la déclaration attendue doit être sur la ligne d'ouverture
        exiger(nom_swift.encode() in lignes[o],
               f"bloc {k} : ligne d'ouverture sans « {nom_swift} »")
        # rien après #\"\"\" sur la ligne d'ouverture (règle Swift multi-lignes)
        apres = lignes[o].split(b'#"""', 1)[1]
        exiger(apres.strip() == b"",
               f"bloc {nom_swift} : contenu après le délimiteur d'ouverture")
        contenu = b"\n".join(lignes[o + 1:f])
        # vérifie que le contenu est de l'UTF-8 valide et fait l'aller-retour
        texte = contenu.decode("utf-8")  # lève UnicodeDecodeError si invalide
        exiger(texte.encode("utf-8") == contenu, f"bloc {nom_swift} : aller-retour UTF-8")
        blocs.append(contenu)
    return blocs


def classifier_plateforme(ligne_directive: bytes) -> str:
    if b"os(macOS)" in ligne_directive:
        return "macos"
    if b"simulator" in ligne_directive:
        return "ios_sim"
    if b"os(iOS)" in ligne_directive:
        return "ios"
    raise Echec(f"directive de compilation inconnue : {ligne_directive!r}")


def extraire_payloads_compiled(octets: bytes) -> dict:
    """Extrait les payloads Base64 de ZeroKitCompiledShaders.swift.

    Retourne {cle: (byteCount, b64_octets)} pour macos / ios_sim / ios.
    Le Base64 est concaténé SANS LF (le wrap 120 du Swift est retiré).
    Le bloc #else (byteCount 0, payload vide sur une ligne) est ignoré.
    """
    exiger(b"\r" not in octets, "ZeroKitCompiledShaders.swift contient un CR")
    lignes = octets.split(b"\n")
    payloads = {}
    i = 0
    while i < len(lignes):
        l = lignes[i]
        if b"byteCount: Int = " in l and i + 1 < len(lignes) \
                and lignes[i + 1].strip().endswith(b'base64Payload: String = """'):
            byte_count = int(l.split(b"=", 1)[1].strip())
            # directive de compilation la plus proche au-dessus
            directive = b""
            j = i - 1
            while j >= 0:
                if lignes[j].lstrip().startswith((b"#if", b"#elseif", b"#else")):
                    directive = lignes[j]
                    break
                j -= 1
            cle = classifier_plateforme(directive)
            k = i + 2
            morceaux = []
            while k < len(lignes) and lignes[k].strip() != b'"""':
                morceaux.append(lignes[k])
                k += 1
            exiger(k < len(lignes), f"payload {cle} : fermeture \"\"\" introuvable")
            exiger(len(morceaux) > 0, f"payload {cle} : payload vide inattendu")
            # wrap Swift : 120 caractères par ligne (dernière ligne plus courte)
            for m in morceaux[:-1]:
                exiger(len(m) == 120,
                       f"payload {cle} : ligne de {len(m)} car. au lieu de 120")
            exiger(1 <= len(morceaux[-1]) <= 120,
                   f"payload {cle} : dernière ligne de wrap invalide")
            b64 = b"".join(morceaux)  # concaténation SANS LF
            exiger(cle not in payloads, f"payload {cle} dupliqué")
            payloads[cle] = (byte_count, b64)
            i = k
        i += 1
    return payloads


# ---------------------------------------------------------------------------
# Vérifications contre les faits établis
# ---------------------------------------------------------------------------

def compter_entry_points(source: str) -> tuple[int, int]:
    v = sum(1 for l in source.split("\n") if l.startswith("vertex "))
    f = sum(1 for l in source.split("\n") if l.startswith("fragment "))
    return v, f


def verifier_tout(blocs: list[bytes], payloads: dict, compiled: bytes) -> dict:
    """Vérifie tous les faits établis ; retourne les métadonnées calculées."""
    meta = {"blocs": []}
    for (nom_swift, _, cle_meta), bloc in zip(BLOCS, blocs):
        sha256 = hashlib.sha256(bloc).hexdigest()
        exiger(sha256 == BLOCS_SHA256[cle_meta],
               f"bloc {cle_meta} : SHA-256 {sha256} != {BLOCS_SHA256[cle_meta]}")
        meta["blocs"].append({
            "cle": cle_meta,
            "octets": len(bloc),
            "fnv": fnv1a64(bloc),
            "sha256": sha256,
        })

    source = blocs[0] + b"\n" + blocs[1] + b"\n" + blocs[2] + b"\n" + blocs[3]
    texte = source.decode("utf-8")
    exiger(len(source) == SOURCE_OCTETS,
           f"source : {len(source)} octets au lieu de {SOURCE_OCTETS}")
    exiger(len(texte) == SOURCE_CARACTERES,
           f"source : {len(texte)} caractères au lieu de {SOURCE_CARACTERES}")
    exiger(fnv1a64(source) == SOURCE_FNV,
           f"source : FNV {fnv1a64(source):#x} != {SOURCE_FNV:#x}")
    exiger(not source.endswith(b"\n"), "source : LF final inattendu")
    v, f = compter_entry_points(texte)
    exiger((v, f) == (SOURCE_VERTEX, SOURCE_FRAGMENT),
           f"source : {v} vertex / {f} fragment au lieu de {SOURCE_VERTEX}/{SOURCE_FRAGMENT}")
    non_ascii = {}
    for c in texte:
        if ord(c) > 127:
            non_ascii[c] = non_ascii.get(c, 0) + 1
    exiger(non_ascii == SOURCE_NON_ASCII,
           f"source : caractères non ASCII {non_ascii} != {SOURCE_NON_ASCII}")
    octets_non_ascii = sum(1 for b in source if b >= 0x80)
    exiger(octets_non_ascii == SOURCE_OCTETS_NON_ASCII,
           f"source : {octets_non_ascii} octets >= 0x80 au lieu de {SOURCE_OCTETS_NON_ASCII}")
    exiger(sum(len(b) for b in blocs) + 3 == len(source),
           "source : somme des blocs + 3 LF != longueur totale")
    meta["source"] = {
        "octets": len(source),
        "caracteres": len(texte),
        "fnv": fnv1a64(source),
        "sha256": hashlib.sha256(source).hexdigest(),
        "vertex": v,
        "fragment": f,
        "octets_non_ascii": octets_non_ascii,
    }
    exiger(meta["source"]["sha256"] == SOURCE_SHA256,
           f"source : SHA-256 {meta['source']['sha256']} != {SOURCE_SHA256}")

    # sourceHash du fichier compilé doit égaler le FNV du source composé
    ligne_hash = [l for l in compiled.split(b"\n") if b"static let sourceHash" in l]
    exiger(len(ligne_hash) == 1, "sourceHash introuvable ou dupliqué dans CompiledShaders")
    valeur_hash = int(ligne_hash[0].split(b"=")[1].strip().rstrip(b";"), 16)
    exiger(valeur_hash == SOURCE_HASH_COMPILED == meta["source"]["fnv"],
           f"sourceHash compilé {valeur_hash:#x} incohérent")

    meta["payloads"] = {}
    exiger(set(payloads) == {p[0] for p in PAYLOADS},
           f"plateformes extraites {sorted(payloads)} != attendues")
    for cle, nom, byte_count, b64_len, fnv_attendu in PAYLOADS:
        bc, b64 = payloads[cle]
        exiger(bc == byte_count, f"{nom} : byteCount {bc} != {byte_count}")
        exiger(len(b64) == b64_len, f"{nom} : Base64 {len(b64)} car. != {b64_len}")
        exiger(len(b64) % 4 == 0, f"{nom} : Base64 non multiple de 4")
        dec = base64.b64decode(b64, validate=True)  # décodage strict
        exiger(len(dec) == byte_count, f"{nom} : décodé {len(dec)} octets != {byte_count}")
        exiger(fnv1a64(dec) == fnv_attendu,
               f"{nom} : FNV décodé {fnv1a64(dec):#x} != {fnv_attendu:#x}")
        exiger(base64.b64encode(dec) == b64, f"{nom} : ré-encodage non canonique")
        sha256 = hashlib.sha256(dec).hexdigest()
        exiger(sha256 == PAYLOADS_SHA256[cle],
               f"{nom} : SHA-256 {sha256} != {PAYLOADS_SHA256[cle]}")
        meta["payloads"][cle] = {
            "nom": nom,
            "octets": byte_count,
            "b64": b64_len,
            "fnv": fnv_attendu,
            "sha256": sha256,
        }
    return meta


# ---------------------------------------------------------------------------
# Émission TOM
# ---------------------------------------------------------------------------

ECHAPPEMENTS = {
    "\\": "\\\\",
    '"': '\\"',
    "\n": "\\n",
    "\t": "\\t",
    "\r": "\\r",
}

def echapper_caractere(c: str) -> str:
    return ECHAPPEMENTS.get(c, c)


def chunkifier(texte: str, budget: int = CHUNK_OCTETS) -> list[str]:
    """Découpe le texte échappé en chunks <= budget octets UTF-8.

    La découpe se fait entre caractères : jamais au milieu d'une séquence
    UTF-8 (les caractères non ASCII restent entiers) ni d'un échappement
    (chaque caractère est échappé atomiquement).
    """
    exiger(budget >= 4, "budget de chunk >= 4 octets requis")
    chunks = []
    courant = ""
    octets_courant = 0
    for c in texte:
        e = echapper_caractere(c)
        n = len(e.encode("utf-8"))
        if courant and octets_courant + n > budget:
            chunks.append(courant)
            courant = ""
            octets_courant = 0
        courant += e
        octets_courant += n
    if courant:
        chunks.append(courant)
    return chunks


def chunkifier_base64(b64: bytes, budget: int = CHUNK_OCTETS) -> list[str]:
    """Découpe un Base64 ASCII en chunks <= budget, multiples de 4."""
    exiger(budget >= 4, "budget Base64 >= 4 caractères requis")
    exiger(len(b64) % 4 == 0, "Base64 non multiple de 4")
    texte = b64.decode("ascii")
    chunks = []
    k = 0
    while k < len(texte):
        n = min(budget, len(texte) - k)
        n -= n % 4
        chunks.append(texte[k:k + n])
        k += n
    return chunks


def emits_getter(nom: str, chunks: list[str], visibilité: str = "pub pure def") -> list[str]:
    """Émet un getter TOM qui concatène les chunks (concat, 2 args exactement)."""
    if not chunks:
        chunks = [""]
    lignes = [f"{visibilité} {nom}() -> String:"]
    lignes.append(f"    let mut s = \"{chunks[0]}\"")
    for c in chunks[1:]:
        lignes.append(f"    s = concat(s, \"{c}\")")
    lignes.append("    return s")
    return lignes


ENTETE_GENERE = "# {nom} — GÉNÉRÉ par generer_msl.py — ne pas éditer à la main."


def emettre_msl_source(blocs: list[bytes], meta: dict) -> str:
    L = []
    L.append(ENTETE_GENERE.format(nom="msl_source.tom"))
    L.append("# Quatre blocs MSL extraits à l'identique (octet par octet) des raw strings")
    L.append("# Swift #\"\"\"...\"\"\"# de ZeroKitShaders.swift, référence ZeroKit commit")
    L.append(f"# {COMMIT_REFERENCE} (lecture seule). UTF-8 et LF préservés, aucune")
    L.append("# normalisation : le contenu va de la ligne suivant l'ouverture à la ligne")
    L.append("# précédant la fermeture, sans LF final (sémantique Swift multi-lignes).")
    L.append("# Littéraux chunkés <= 12000 octets UTF-8 (choix prudent validé avec")
    L.append("# tomc 2.0.0 / LLVM 18), frontières entre caractères, concat à exactement")
    L.append("# 2 arguments.")
    L.append("")
    for (nom_swift, nom_tom, _), bloc in zip(BLOCS, blocs):
        texte = bloc.decode("utf-8")
        chunks = chunkifier(texte)
        L.append(f"# Bloc Swift « {nom_swift} » : {len(bloc)} octets, "
                 f"{len(chunks)} chunks.")
        L.extend(emits_getter(nom_tom, chunks))
        L.append("")
    L.append("# Composition canonique du Swift :")
    L.append("#   source = sharedHeaderAndMath + \"\\n\" + sharedCorePasses + \"\\n\"")
    L.append("#           + uiSolidFragmentSource + \"\\n\" + coreBody   (sans LF final)")
    L.append("pub pure def source_msl() -> String:")
    L.append("    let s1 = concat(shared_header_and_math(), \"\\n\")")
    L.append("    let s2 = concat(s1, shared_core_passes())")
    L.append("    let s3 = concat(s2, \"\\n\")")
    L.append("    let s4 = concat(s3, ui_solid_fragment_source())")
    L.append("    let s5 = concat(s4, \"\\n\")")
    L.append("    return concat(s5, core_body())")
    L.append("")
    return "\n".join(L)


def emettre_msl_payloads(payloads: dict, meta: dict) -> str:
    L = []
    L.append(ENTETE_GENERE.format(nom="msl_payloads.tom"))
    L.append("# Payloads Base64 canoniques (sans LF) des metallib précompilées, extraits")
    L.append("# de ZeroKitCompiledShaders.swift, référence ZeroKit commit")
    L.append(f"# {COMMIT_REFERENCE} (lecture seule). Le wrap Swift de 120 caractères est")
    L.append("# concaténé SANS LF avant tout décodage (std.encoding.base64_decode strict).")
    L.append("# Chunks de littéraux multiples de 4 et <= 12000 caractères (choix")
    L.append("# prudent validé avec tomc 2.0.0 / LLVM 18), concat à 2 arguments. Ce sont des")
    L.append("# String TOM (Base64 ASCII) : les metallib binaires s'obtiennent par")
    L.append("# base64_decode en Array[UInt], jamais par une String binaire.")
    L.append("# Chaque plateforme expose aussi son byteCount (octets décodés), la")
    L.append("# longueur du Base64 et le FNV-1a 64 du décodé (métadonnées revérifiées")
    L.append("# par le générateur contre les faits établis).")
    L.append("")
    for cle, nom, _, _, _ in PAYLOADS:
        _, b64 = payloads[cle]
        p = meta["payloads"][cle]
        chunks = chunkifier_base64(b64)
        L.append(f"# Plateforme {nom} : {len(b64)} caractères Base64, {len(chunks)} chunks, "
                 f"{p['octets']} octets décodés.")
        L.extend(emits_getter(f"payload_{cle}_base64", chunks))
        L.append("")
        L.append(f"pub pure def payload_{cle}_octets() -> Int:")
        L.append(f"    return {p['octets']}")
        L.append("")
        L.append(f"pub pure def payload_{cle}_b64() -> Int:")
        L.append(f"    return {p['b64']}")
        L.append("")
        L.append(f"pub pure def payload_{cle}_fnv() -> UInt:")
        L.append(f"    return 0x{p['fnv']:016x}")
        L.append("")
    return "\n".join(L)


# Gabarit des helpers TOM pur de msl_data.tom (code statique, identique à
# chaque génération ; seules les métadonnées changent avec les données).
GABARIT_HELPERS = '''
import std.encoding

# --- FNV-1a 64 bits, arithmétique wrapping explicite -------------------------
# L'arithmétique Int/UInt de TOM est CHECKED (TOM-RUN-001) : « h * prime »
# déborderait et arrêterait le programme. Wrapping explicite :
#   - add64 : a + b mod 2^64 sans jamais déborder. Si a <= MAX - b alors
#     a + b ne déborde pas ; sinon a + b - 2^64 = (a - (MAX - b)) - 1, et les
#     deux soustractions restent dans [0, MAX] par construction ;
#   - mul_prime : h * 0x100000001B3 mod 2^64 = shl(h, 40) + h * 435 avec
#     435 = 2^8 + 2^7 + 2^5 + 2^4 + 2^1 + 2^0. shl perd les bits sortants
#     (wrapping natif ; seul un décalage >= 64 piège, TOM-RUN-010) et chaque
#     addition passe par add64.
# Validé sur vecteurs Python indépendants (test_msl.tom, groupe G5).
# Précondition de fnv1a_bytes : chaque élément est un octet 0...255, comme
# ceux produits par string_bytes et base64_decode.

pub pure def add64(a: UInt, b: UInt) -> UInt:
    let max_u = bit_not(int_to_uint(0))
    let limite = max_u - b
    if a <= limite:
        return a + b
    return (a - limite) - int_to_uint(1)

pub pure def mul_prime(h: UInt) -> UInt:
    let mut t = shl(h, 40)
    t = add64(t, h)
    t = add64(t, shl(h, 1))
    t = add64(t, shl(h, 4))
    t = add64(t, shl(h, 5))
    t = add64(t, shl(h, 7))
    t = add64(t, shl(h, 8))
    return t

pub pure def fnv1a_bytes(data: Array[UInt]) -> UInt:
    let mut h: UInt = 0xcbf29ce484222325
    for b in data:
        h = mul_prime(bit_xor(h, b))
    return h

pub pure def fnv1a_string(s: String) -> UInt:
    return fnv1a_bytes(string_bytes(s))

# --- Base64 ------------------------------------------------------------------
# Le décodage std.encoding.base64_decode vérifie l'alphabet, la longueur et
# la structure du padding, mais pas les bits inutilisés du padding. La
# canonicalité des payloads est donc aussi vérifiée par ré-encodage et
# comparaison octet par octet. b64_encode_rapide fait les array_push dans la
# boucle ; il est validé contre std.encoding.base64_encode sur les vecteurs
# RFC 4648 et sur des extraits des vrais payloads (test_msl.tom).

pub pure def b64_decode_strict(s: String) -> Option[Array[UInt]]:
    return encoding.base64_decode(s)

pure def alphabet_b64() -> String:
    return "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"

pub pure def b64_encode_rapide(data: Array[UInt]) -> String:
    let alpha = alphabet_b64()
    let n = array_len[UInt](data)
    let mut r = array_new[UInt]()
    let mut i = 0
    while i < n:
        let b0 = uint_to_int(bit_and(data[i], 255))
        let reste = n - i
        let mut b1 = 0
        let mut b2 = 0
        if reste >= 2:
            b1 = uint_to_int(bit_and(data[i + 1], 255))
        if reste >= 3:
            b2 = uint_to_int(bit_and(data[i + 2], 255))
        r = array_push[UInt](r, int_to_uint(byte_at(alpha, b0 / 4)))
        r = array_push[UInt](r, int_to_uint(byte_at(alpha, (b0 % 4) * 16 + b1 / 16)))
        if reste >= 2:
            r = array_push[UInt](r, int_to_uint(byte_at(alpha, (b1 % 16) * 4 + b2 / 64)))
        else:
            r = array_push[UInt](r, int_to_uint(61))
        if reste >= 3:
            r = array_push[UInt](r, int_to_uint(byte_at(alpha, b2 % 64)))
        else:
            r = array_push[UInt](r, int_to_uint(61))
        i += 3
    match string_from_bytes(r):
        Ok(t):
            return t
        Err(_):
            return ""

# --- Points d'entrée MSL -----------------------------------------------------
# Un point d'entrée est une ligne commençant par « vertex » ou « fragment »
# (colonne 0), comme dans le source Swift de référence (5 vertex + 11 fragment).

pub struct EntryPoints:
    vertex: Int
    fragment: Int

pure def prefixe_a(s: String, i: Int, motif: String) -> Bool:
    let m = byte_len(motif)
    if i + m > byte_len(s):
        return false
    let mut k = 0
    while k < m:
        if byte_at(s, i + k) != byte_at(motif, k):
            return false
        k += 1
    return true

pub pure def compte_entry_points(s: String) -> EntryPoints:
    let n = byte_len(s)
    let mut v = 0
    let mut f = 0
    let mut i = 0
    let mut debut = true
    while i < n:
        let c = byte_at(s, i)
        if debut:
            if prefixe_a(s, i, "vertex "):
                v += 1
            else:
                if prefixe_a(s, i, "fragment "):
                    f += 1
            debut = false
        if c == 10:
            debut = true
        i += 1
    return EntryPoints(v, f)
'''


def emettre_msl_data(meta: dict) -> str:
    L = []
    L.append(ENTETE_GENERE.format(nom="msl_data.tom"))
    L.append("# Helpers TOM pur (FNV-1a 64 wrapping, Base64, points d'entrée MSL) et")
    L.append("# métadonnées de référence de la brique ZeroKit MSL. Référence ZeroKit commit")
    L.append(f"# {COMMIT_REFERENCE} (lecture seule) ; toutes les valeurs ci-dessous sont")
    L.append("# revérifiées par generer_msl.py contre les faits établis avant émission")
    L.append("# (longueurs, FNV-1a 64, points d'entrée, décodage strict et ré-encodage")
    L.append("# canonique des payloads).")
    L.append(GABARIT_HELPERS.strip("\n"))
    L.append("")
    L.append("# --- Métadonnées de référence ---------------------------------------")
    L.append("")

    def meta_int(nom: str, valeur: int) -> None:
        L.append(f"pub pure def {nom}() -> Int:")
        L.append(f"    return {valeur}")
        L.append("")

    def meta_uint(nom: str, valeur: int) -> None:
        L.append(f"pub pure def {nom}() -> UInt:")
        L.append(f"    return 0x{valeur:016x}")
        L.append("")

    s = meta["source"]
    meta_int("source_octets", s["octets"])
    meta_int("source_caracteres", s["caracteres"])
    meta_uint("source_fnv", s["fnv"])
    meta_int("source_vertex", s["vertex"])
    meta_int("source_fragment", s["fragment"])
    meta_int("source_octets_non_ascii", s["octets_non_ascii"])
    for b in meta["blocs"]:
        meta_int(f"{b['cle']}_octets", b["octets"])
        meta_uint(f"{b['cle']}_fnv", b["fnv"])
    return "\n".join(L).rstrip("\n") + "\n"


# ---------------------------------------------------------------------------
# Pilotage
# ---------------------------------------------------------------------------

def generer(reference: str) -> dict:
    """Extrait, vérifie et retourne {nom_fichier: contenu} (déterministe)."""
    verifier_commit(reference)
    shaders = lire_binaire(os.path.join(reference, FICHIER_SHADERS))
    compiled = lire_binaire(os.path.join(reference, FICHIER_COMPILED))
    blocs = extraire_blocs_shaders(shaders)
    payloads = extraire_payloads_compiled(compiled)
    meta = verifier_tout(blocs, payloads, compiled)
    fichiers = {
        "msl_source.tom": emettre_msl_source(blocs, meta),
        "msl_payloads.tom": emettre_msl_payloads(payloads, meta),
        "msl_data.tom": emettre_msl_data(meta),
    }
    return {"fichiers": fichiers, "meta": meta}


def main() -> int:
    ap = argparse.ArgumentParser(description="Générateur déterministe de la brique ZeroKit MSL en TOM.")
    ap.add_argument("--reference", default="/tmp/ZeroKit-reference",
                    help="checkout Git ZeroKit au commit épinglé (défaut : /tmp/ZeroKit-reference)")
    ap.add_argument("--out", required=True, help="répertoire de sortie des modules TOM")
    ap.add_argument("--check", action="store_true",
                    help="ne rien écrire : compare la génération aux fichiers de --out")
    args = ap.parse_args()

    try:
        resultat = generer(args.reference)
    except Echec as e:
        print(f"ÉCHEC de génération : {e}", file=sys.stderr)
        return 1
    except (OSError, UnicodeDecodeError, ValueError) as e:
        print(f"ÉCHEC de génération : {type(e).__name__}: {e}", file=sys.stderr)
        return 1

    fichiers = resultat["fichiers"]
    meta = resultat["meta"]

    if args.check:
        ecarts = 0
        for nom, contenu in fichiers.items():
            path = os.path.join(args.out, nom)
            if not os.path.exists(path):
                print(f"{nom} : ABSENT de {args.out}")
                ecarts += 1
                continue
            with open(path, "rb") as f:
                existant = f.read()
            if existant == contenu.encode("utf-8"):
                print(f"{nom} : identique (SHA-256 {hashlib.sha256(existant).hexdigest()})")
            else:
                print(f"{nom} : DIFFÈRE de la régénération")
                ecarts += 1
        return 1 if ecarts else 0

    os.makedirs(args.out, exist_ok=True)
    for nom, contenu in fichiers.items():
        path = os.path.join(args.out, nom)
        with open(path, "wb") as f:
            f.write(contenu.encode("utf-8"))
        print(f"{nom} : {len(contenu.encode('utf-8'))} octets, "
              f"SHA-256 {hashlib.sha256(contenu.encode('utf-8')).hexdigest()}")

    s = meta["source"]
    print(f"source MSL : {s['octets']} octets / {s['caracteres']} caractères, "
          f"FNV-1a 0x{s['fnv']:016x}, {s['vertex']} vertex + {s['fragment']} fragment, "
          f"SHA-256 {s['sha256']}")
    for b in meta["blocs"]:
        print(f"  bloc {b['cle']} : {b['octets']} octets, FNV-1a 0x{b['fnv']:016x}")
    for cle, nom, _, _, _ in PAYLOADS:
        p = meta["payloads"][cle]
        print(f"payload {nom} : {p['octets']} octets, Base64 {p['b64']} car., "
              f"FNV-1a 0x{p['fnv']:016x}, SHA-256 {p['sha256']}")
    print("Tous les faits établis sont vérifiés.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
