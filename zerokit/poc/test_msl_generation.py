#!/usr/bin/env python3
"""test_msl_generation.py — Vérifications de génération de la brique ZeroKit MSL.

Contrôles en Python stdlib, précédés de la vérification fail-closed du HEAD
Git de la référence :

1. DÉTERMINISME : generer_msl.py est exécuté deux fois dans deux répertoires
   temporaires différents ; les trois modules TOM produits doivent être
   identiques octet par octet (SHA-256 affichés), et identiques aux fichiers
   présents dans le répertoire poc (pas de dérive). Le mode --check du
   générateur doit aussi rendre 0.

2. ORACLE INDÉPENDANT : ce script ré-extrait la référence Swift avec du code
   INDÉPENDANT de generer_msl.py (expressions régulières sur le fichier
   entier, alors que le générateur découpe ligne par ligne), revérifie les
   faits établis en dur, puis parse les littéraux des modules TOM générés
   (déséchappement + concaténation des chunks) et compare OCTET PAR OCTET :
   les quatre blocs MSL, le source composé, les trois Base64 canoniques, les
   métadonnées de msl_data.tom et msl_payloads.tom, ainsi que le corps de
   source_msl() qui doit correspondre exactement à la composition canonique.

3. HYGIÈNE : aucun chemin absolu ni timestamp dans les fichiers générés.

4. GARDES : budgets de chunks invalides, getter vide, payload vide et référence
   non Git produisent des erreurs explicites, jamais une boucle ou un IndexError.

Usage : python3 test_msl_generation.py [--reference DIR] [--poc DIR]
Code de sortie 0 si tout passe, 1 sinon.
"""

import argparse
import hashlib
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

# Faits établis (ground truth de l'exploration, redéclarés ici indépendamment
# de generer_msl.py).
COMMIT_REFERENCE = "d1960d9f5560425f554ef22cd322b2258c946773"
SOURCE_OCTETS = 154150
SOURCE_CARACTERES = 154142
SOURCE_FNV = 0x1BCB7617074A86E8
SOURCE_SHA256 = "30f5032a726573891209482ab633c38cf96cd8f663d254afa1e8634b520f405b"
SOURCE_VERTEX = 5
SOURCE_FRAGMENT = 11
SOURCE_OCTETS_NON_ASCII = 12
BLOCS_SWIFT = ["sharedHeaderAndMath", "sharedCorePasses", "uiSolidFragmentSource", "coreBody"]
BLOCS_TOM = ["shared_header_and_math", "shared_core_passes", "ui_solid_fragment_source", "core_body"]
BLOCS_SHA256 = [
    "67c849334a6d20999c8e32b460ccc62f369219e1be486a631d9ce615458ad51a",
    "4317ed24f6c276a09bc2d15081039184b32f87ffcef4ce1b6c8eb7ca2acac50e",
    "f75cdba5d341437eb5a7158e4d65341b6d1412cb9fcb71cc259119a5f6b600d5",
    "cb4c609b1dbf59db7aa7e3cd6623ff1944e1d6ffeb2d41195965aab56c965f43",
]
PAYLOADS = [
    ("macos", "payload_macos_base64", 164890, 219856, 0x8C9A2C617FF9FF24),
    ("ios_sim", "payload_ios_sim_base64", 170122, 226832, 0x6D174555A29A581D),
    ("ios", "payload_ios_base64", 169706, 226276, 0xA25B3301F087FED4),
]
PAYLOADS_SHA256 = {
    "macos": "6b5592ce1fa5641a8da6d1859dbe491ca4080a6bb9e3a31371e9c6c83ba47a5d",
    "ios_sim": "ca26dde127e35b1e819738b77d72fefc583b4aa90865af8717f692cf7258feb7",
    "ios": "063e8deb3efe94195188d175cb2a1a2d8891c8ddc74256d3f7df889d3ba79031",
}
FICHIERS_GENERES = ["msl_source.tom", "msl_payloads.tom", "msl_data.tom"]

NB_ECHECS = 0


def ok(msg: str) -> None:
    print(f"  OK   {msg}")


def echec(msg: str) -> None:
    global NB_ECHECS
    NB_ECHECS += 1
    print(f"  ÉCHEC {msg}")


def attendre(cond: bool, msg: str) -> None:
    if cond:
        ok(msg)
    else:
        echec(msg)


def commit_reference_valide(reference: str) -> bool:
    """Vérification Git indépendante et fail-closed du commit épinglé."""
    try:
        r = subprocess.run(["git", "-C", reference, "rev-parse", "HEAD"],
                           capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as e:
        echec(f"commit de référence impossible à vérifier : {e}")
        return False
    if r.returncode != 0:
        echec(f"référence non Git ou illisible : {r.stderr.strip()}")
        return False
    obtenu = r.stdout.strip()
    attendre(obtenu == COMMIT_REFERENCE,
             f"HEAD de référence == commit épinglé {COMMIT_REFERENCE}")
    return obtenu == COMMIT_REFERENCE


def fnv1a64(data: bytes) -> int:
    """FNV-1a 64 bits — troisième implémentation (indépendante des deux autres)."""
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


# ---------------------------------------------------------------------------
# 1. Extraction indépendante (regex sur le fichier entier)
# ---------------------------------------------------------------------------

def extraction_independante(reference: str) -> dict:
    with open(os.path.join(reference, "Sources/ZeroKitCore/Shaders/ZeroKitShaders.swift"), "rb") as f:
        shaders = f.read()
    with open(os.path.join(reference, "Sources/ZeroKitCore/Shaders/ZeroKitCompiledShaders.swift"), "rb") as f:
        compiled = f.read()

    # Noms des déclarations dans l'ordre (regex dédiée).
    noms = re.findall(rb"static let (\w+): String = #\"\"\"", shaders)
    attendre([n.decode() for n in noms] == BLOCS_SWIFT,
             f"noms des 4 blocs Swift dans l'ordre : {[n.decode() for n in noms]}")

    # Contenus : du LF suivant #\"\"\" au LF précédant \"\"\"# (regex DOTALL non gloutonne).
    blocs = re.findall(rb'#"""\n(.*?)\n"""#', shaders, re.DOTALL)
    attendre(len(blocs) == 4, f"4 blocs extraits par regex (trouvés : {len(blocs)})")
    if len(blocs) == 4:
        for nom, bloc, sha_attendu in zip(BLOCS_SWIFT, blocs, BLOCS_SHA256):
            attendre(hashlib.sha256(bloc).hexdigest() == sha_attendu,
                     f"bloc indépendant {nom} : SHA-256 figé")

    source = blocs[0] + b"\n" + blocs[1] + b"\n" + blocs[2] + b"\n" + blocs[3]
    attendre(len(source) == SOURCE_OCTETS, f"source indépendant : {len(source)} octets == {SOURCE_OCTETS}")
    attendre(len(source.decode("utf-8")) == SOURCE_CARACTERES,
             f"source indépendant : {SOURCE_CARACTERES} caractères")
    attendre(fnv1a64(source) == SOURCE_FNV, f"source indépendant : FNV-1a 0x{fnv1a64(source):016x}")
    attendre(hashlib.sha256(source).hexdigest() == SOURCE_SHA256,
             "source indépendant : SHA-256 figé")
    attendre(not source.endswith(b"\n"), "source indépendant : pas de LF final")
    texte = source.decode("utf-8")
    v = sum(1 for l in texte.split("\n") if l.startswith("vertex "))
    fr = sum(1 for l in texte.split("\n") if l.startswith("fragment "))
    attendre((v, fr) == (SOURCE_VERTEX, SOURCE_FRAGMENT), f"source indépendant : {v} vertex + {fr} fragment")
    attendre(sum(1 for b in source if b >= 0x80) == SOURCE_OCTETS_NON_ASCII,
             "source indépendant : 12 octets >= 0x80")

    # Payloads : byteCount puis base64Payload = \"\"\" ... \"\"\" (regex DOTALL).
    motif = re.compile(
        rb"byteCount: Int = (\d+)\n\s*private static let base64Payload: String = \"\"\"\n(.*?)\n\"\"\"",
        re.DOTALL)
    trouves = motif.findall(compiled)
    attendre(len(trouves) == 3, f"3 payloads extraits par regex (trouvés : {len(trouves)})")
    payloads = {}
    for (cle, _nom_tom, bc_att, b64_att, fnv_att), (bc_str, contenu) in zip(PAYLOADS, trouves):
        bc = int(bc_str)
        b64 = contenu.replace(b"\n", b"")  # wrap 120 concaténé SANS LF
        dec = __import__("base64").b64decode(b64, validate=True)
        attendre(bc == bc_att, f"payload {cle} indépendant : byteCount {bc}")
        attendre(len(b64) == b64_att, f"payload {cle} indépendant : Base64 {len(b64)} car.")
        attendre(len(dec) == bc_att, f"payload {cle} indépendant : décodé {len(dec)} octets")
        attendre(fnv1a64(dec) == fnv_att, f"payload {cle} indépendant : FNV-1a 0x{fnv1a64(dec):016x}")
        attendre(hashlib.sha256(dec).hexdigest() == PAYLOADS_SHA256[cle],
                 f"payload {cle} indépendant : SHA-256 figé")
        attendre(__import__("base64").b64encode(dec) == b64, f"payload {cle} indépendant : ré-encodage canonique")
        payloads[cle] = (bc, b64)
    # sourceHash du fichier compilé == FNV du source composé
    m = re.search(rb"static let sourceHash: UInt64 = 0x([0-9a-f]+)", compiled)
    attendre(m is not None and int(m.group(1), 16) == SOURCE_FNV,
             "sourceHash compilé == FNV du source composé")
    return {"blocs": blocs, "source": source, "payloads": payloads}


# ---------------------------------------------------------------------------
# 2. Parsing des modules TOM générés (format d'émission connu)
# ---------------------------------------------------------------------------

RE_GETTER = re.compile(r"^pub pure def (\w+)\(\) -> String:$")
RE_PREMIER = re.compile(r'^    let mut s = "(.*)"$')
RE_SUITE = re.compile(r'^    s = concat\(s, "(.*)"\)$')
RE_META = re.compile(r"^pub pure def (\w+)\(\) -> (Int|UInt):$")
RE_RETURN = re.compile(r"^    return (0x[0-9a-fA-F]+|\d+)$")


def desechapper(litteral: str) -> bytes:
    """Déséchappe un littéral TOM émis par le générateur (\\, \", \\n, \\t, \\r)."""
    out = bytearray()
    i = 0
    while i < len(litteral):
        c = litteral[i]
        if c == "\\":
            i += 1
            if i >= len(litteral):
                raise ValueError("échappement final tronqué")
            e = litteral[i]
            mapping = {"n": 10, "t": 9, "r": 13, "\\": 92, '"': 34}
            if e not in mapping:
                raise ValueError(f"échappement inconnu : \\{e}")
            out.append(mapping[e])
        else:
            out.extend(c.encode("utf-8"))
        i += 1
    return bytes(out)


def parser_getters(contenu: str) -> tuple[dict, set]:
    """Parse les getters `-> String` à chunks du format d'émission.

    Retourne ({nom: octets}, {noms ignorés}) : une fonction `-> String` dont
    le corps ne commence pas par un littéral de chunk (ex. source_msl, qui
    compose les getters) est ignorée et signalée dans le second ensemble.
    """
    getters = {}
    ignores = set()
    lignes = contenu.split("\n")
    i = 0
    while i < len(lignes):
        m = RE_GETTER.match(lignes[i])
        if not m:
            i += 1
            continue
        nom = m.group(1)
        i += 1
        m1 = RE_PREMIER.match(lignes[i]) if i < len(lignes) else None
        if not m1:
            # pas un getter à chunks : on saute le corps de la fonction
            ignores.add(nom)
            while i < len(lignes) and not lignes[i].startswith("pub pure def "):
                i += 1
            continue
        morceaux = [m1.group(1)]
        i += 1
        while i < len(lignes):
            m2 = RE_SUITE.match(lignes[i])
            if not m2:
                break
            morceaux.append(m2.group(1))
            i += 1
        if i >= len(lignes) or lignes[i] != "    return s":
            raise ValueError(f"getter {nom} : « return s » attendu")
        i += 1
        getters[nom] = b"".join(desechapper(m) for m in morceaux)
    return getters, ignores


def parser_metadata(contenu: str) -> dict:
    """Parse les métadonnées `-> Int` / `-> UInt` ; {nom: valeur}."""
    meta = {}
    lignes = contenu.split("\n")
    i = 0
    while i < len(lignes):
        m = RE_META.match(lignes[i])
        if not m:
            i += 1
            continue
        nom = m.group(1)
        if i + 1 >= len(lignes):
            raise ValueError(f"métadonnée {nom} : return manquant")
        r = RE_RETURN.match(lignes[i + 1])
        if not r:
            raise ValueError(f"métadonnée {nom} : ligne return inattendue")
        valeur = int(r.group(1), 16) if r.group(1).startswith("0x") else int(r.group(1))
        meta[nom] = valeur
        i += 2
    return meta


# ---------------------------------------------------------------------------
# 3. Contrôles
# ---------------------------------------------------------------------------

def controle_determinisme(generateur: str, reference: str, poc: str) -> None:
    print("[1] Déterminisme de la génération (deux répertoires différents)")
    with tempfile.TemporaryDirectory(prefix="msl-port-gen1-") as d1, \
         tempfile.TemporaryDirectory(prefix="msl-port-gen2-") as d2:
        for d in (d1, d2):
            r = subprocess.run([sys.executable, generateur, "--reference", reference, "--out", d],
                               capture_output=True, text=True)
            if r.returncode != 0:
                echec(f"generer_msl.py --out {d} : code {r.returncode} : {r.stderr.strip()}")
                return
        for nom in FICHIERS_GENERES:
            with open(os.path.join(d1, nom), "rb") as f:
                b1 = f.read()
            with open(os.path.join(d2, nom), "rb") as f:
                b2 = f.read()
            attendre(b1 == b2, f"{nom} : deux générations identiques "
                               f"(SHA-256 {hashlib.sha256(b1).hexdigest()})")
            chemin_poc = os.path.join(poc, nom)
            if not os.path.exists(chemin_poc):
                echec(f"{nom} : absent du répertoire poc")
                continue
            with open(chemin_poc, "rb") as f:
                bp = f.read()
            attendre(bp == b1, f"{nom} : fichier poc identique à la régénération (pas de dérive)")
    r = subprocess.run([sys.executable, generateur, "--reference", reference,
                        "--out", poc, "--check"], capture_output=True, text=True)
    attendre(r.returncode == 0, f"generer_msl.py --check : code {r.returncode}")


def controle_oracle(reference: str, poc: str) -> None:
    print("[2] Oracle indépendant : extraction regex vs littéraux TOM (octet par octet)")
    ext = extraction_independante(reference)

    with open(os.path.join(poc, "msl_source.tom"), "r", encoding="utf-8") as f:
        source_tom = f.read()
    with open(os.path.join(poc, "msl_payloads.tom"), "r", encoding="utf-8") as f:
        payloads_tom = f.read()
    with open(os.path.join(poc, "msl_data.tom"), "r", encoding="utf-8") as f:
        data_tom = f.read()

    getters_source, ignores_source = parser_getters(source_tom)
    attendre(ignores_source == {"source_msl"},
             f"msl_source.tom : seule source_msl est hors getters à chunks (ignorés : {sorted(ignores_source)})")
    for nom_tom, bloc in zip(BLOCS_TOM, ext["blocs"]):
        attendre(nom_tom in getters_source, f"msl_source.tom : getter {nom_tom} présent")
        if nom_tom in getters_source:
            attendre(getters_source[nom_tom] == bloc,
                     f"msl_source.tom : {nom_tom} == extraction indépendante "
                     f"({len(bloc)} octets, FNV-1a 0x{fnv1a64(bloc):016x})")
    recompose = (getters_source.get(BLOCS_TOM[0], b"") + b"\n"
                 + getters_source.get(BLOCS_TOM[1], b"") + b"\n"
                 + getters_source.get(BLOCS_TOM[2], b"") + b"\n"
                 + getters_source.get(BLOCS_TOM[3], b""))
    attendre(recompose == ext["source"],
             f"msl_source.tom : source recomposé == extraction indépendante "
             f"({len(ext['source'])} octets, FNV-1a 0x{fnv1a64(ext['source']):016x}, "
             f"SHA-256 {hashlib.sha256(ext['source']).hexdigest()})")

    # Corps de source_msl() : composition canonique exacte.
    corps_attendu = (
        "pub pure def source_msl() -> String:\n"
        "    let s1 = concat(shared_header_and_math(), \"\\n\")\n"
        "    let s2 = concat(s1, shared_core_passes())\n"
        "    let s3 = concat(s2, \"\\n\")\n"
        "    let s4 = concat(s3, ui_solid_fragment_source())\n"
        "    let s5 = concat(s4, \"\\n\")\n"
        "    return concat(s5, core_body())\n"
    )
    attendre(corps_attendu in source_tom, "msl_source.tom : corps de source_msl() = composition canonique")

    getters_payloads, ignores_payloads = parser_getters(payloads_tom)
    attendre(ignores_payloads == set(),
             f"msl_payloads.tom : tous les getters sont à chunks (ignorés : {sorted(ignores_payloads)})")
    for cle, nom_tom, bc, b64_len, fnv in PAYLOADS:
        attendre(nom_tom in getters_payloads, f"msl_payloads.tom : getter {nom_tom} présent")
        if nom_tom in getters_payloads:
            obtenu = getters_payloads[nom_tom]
            attendu = ext["payloads"][cle][1]
            attendre(obtenu == attendu,
                     f"msl_payloads.tom : {nom_tom} == extraction indépendante "
                     f"({len(attendu)} car., décodé {bc} octets, FNV-1a 0x{fnv:016x})")

    meta_data = parser_metadata(data_tom)
    meta_payloads = parser_metadata(payloads_tom)
    source = ext["source"]
    texte = source.decode("utf-8")
    attendus_data = {
        "source_octets": len(source),
        "source_caracteres": len(texte),
        "source_fnv": fnv1a64(source),
        "source_vertex": sum(1 for l in texte.split("\n") if l.startswith("vertex ")),
        "source_fragment": sum(1 for l in texte.split("\n") if l.startswith("fragment ")),
        "source_octets_non_ascii": sum(1 for b in source if b >= 0x80),
    }
    for nom_tom, bloc in zip(BLOCS_TOM, ext["blocs"]):
        cle = {"shared_header_and_math": "bloc_header", "shared_core_passes": "bloc_passes",
               "ui_solid_fragment_source": "bloc_uisolid", "core_body": "bloc_corebody"}[nom_tom]
        attendus_data[f"{cle}_octets"] = len(bloc)
        attendus_data[f"{cle}_fnv"] = fnv1a64(bloc)
    attendus_payloads = {}
    for cle, _nom_tom, bc, b64_len, fnv in PAYLOADS:
        attendus_payloads[f"payload_{cle}_octets"] = bc
        attendus_payloads[f"payload_{cle}_b64"] = b64_len
        attendus_payloads[f"payload_{cle}_fnv"] = fnv
    for nom, valeur in attendus_data.items():
        attendre(meta_data.get(nom) == valeur,
                 f"msl_data.tom : métadonnée {nom} = {valeur}" +
                 (f" (0x{valeur:016x})" if valeur > 9999 else ""))
    attendre(len(meta_data) == len(attendus_data),
             f"msl_data.tom : {len(meta_data)} métadonnées (attendu {len(attendus_data)})")
    for nom, valeur in attendus_payloads.items():
        attendre(meta_payloads.get(nom) == valeur,
                 f"msl_payloads.tom : métadonnée {nom} = {valeur}" +
                 (f" (0x{valeur:016x})" if valeur > 9999 else ""))
    attendre(len(meta_payloads) == len(attendus_payloads),
             f"msl_payloads.tom : {len(meta_payloads)} métadonnées (attendu {len(attendus_payloads)})")


def controle_hygiene(poc: str) -> None:
    print("[3] Hygiène des fichiers générés (pas de chemin absolu ni timestamp)")
    for nom in FICHIERS_GENERES:
        with open(os.path.join(poc, nom), "rb") as f:
            contenu = f.read()
        attendre(b"/tmp/" not in contenu and b"/Users/" not in contenu,
                 f"{nom} : aucun chemin absolu")
        attendre(re.search(rb"20\d{2}-\d{2}-\d{2}", contenu) is None,
                 f"{nom} : aucun timestamp ISO")
        attendre(b"\r" not in contenu, f"{nom} : aucun CR (LF uniquement)")
        attendre(contenu.endswith(b"\n") and not contenu.endswith(b"\n\n"),
                 f"{nom} : terminé par un seul LF")


def controle_gardes_generateur(generateur: str) -> None:
    print("[4] Gardes du générateur (cas limites et échecs explicites)")
    spec = importlib.util.spec_from_file_location("generer_msl_gardes", generateur)
    if spec is None or spec.loader is None:
        echec("impossible de charger generer_msl.py pour les tests de gardes")
        return
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    def attend_echec(fn, msg: str) -> None:
        try:
            fn()
        except module.Echec:
            ok(msg)
        except Exception as e:
            echec(f"{msg} — exception inattendue {type(e).__name__}: {e}")
        else:
            echec(f"{msg} — aucune erreur levée")

    attend_echec(lambda: module.chunkifier_base64(b"AAAA", 3),
                 "budget Base64 < 4 refusé explicitement")
    attend_echec(lambda: module.chunkifier("é", 3),
                 "budget de chunk UTF-8 < 4 refusé explicitement")
    attendre(module.chunkifier_base64(b"AAAAAAAA", 5) == ["AAAA", "AAAA"],
             "budget Base64 non multiple de 4 mais >= 4 : chunks multiples de 4")
    attendre(module.emits_getter("vide", []) == [
        "pub pure def vide() -> String:",
        "    let mut s = \"\"",
        "    return s",
    ], "getter sans chunks : chaîne vide émise sans IndexError")
    with tempfile.TemporaryDirectory(prefix="msl-port-non-git-") as d:
        attend_echec(lambda: module.verifier_commit(d),
                     "référence non Git refusée explicitement (fail-closed)")
    payload_vide = (
        b"#if os(macOS)\n"
        b"byteCount: Int = 0\n"
        b"private static let base64Payload: String = \"\"\"\n"
        b"\"\"\"\n"
        b"#endif\n"
    )
    attend_echec(lambda: module.extraire_payloads_compiled(payload_vide),
                 "payload triple-quote vide rejeté sans IndexError")


def main() -> int:
    ap = argparse.ArgumentParser(description="Vérifications de génération de la brique ZeroKit MSL.")
    ap.add_argument("--reference", default="/tmp/ZeroKit-reference")
    ap.add_argument("--poc", default=os.path.dirname(os.path.abspath(__file__)))
    args = ap.parse_args()

    generateur = os.path.join(args.poc, "generer_msl.py")
    if not os.path.exists(generateur):
        print(f"ÉCHEC : {generateur} introuvable", file=sys.stderr)
        return 1

    print("[0] Commit épinglé de la référence")
    if not commit_reference_valide(args.reference):
        return 1
    controle_determinisme(generateur, args.reference, args.poc)
    controle_oracle(args.reference, args.poc)
    controle_hygiene(args.poc)
    controle_gardes_generateur(generateur)

    if NB_ECHECS:
        print(f"\ntest_msl_generation : {NB_ECHECS} ÉCHEC(S)")
        return 1
    print("\ntest_msl_generation : tous les contrôles passent")
    return 0


if __name__ == "__main__":
    sys.exit(main())
