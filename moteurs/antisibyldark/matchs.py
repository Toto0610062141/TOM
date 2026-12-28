#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# matchs.py — Runner de matchs UCI pour AntiSybilDark (écrit de zéro).
#
# Arbitre les parties avec python-chess, gère une vraie horloge
# (wtime/btime/winc/binc décrémentés), adjudue les nulles longues, et
# agrège le score avec un intervalle de confiance sur l'Elo.
#
# Usage :
#   python3 matchs.py --games 40 --base 300 --inc 50 \
#       --a ~/moteurs/bin/antisibyldark --acwd ~/moteurs/bin \
#       --b ~/moteurs/sybil/sybil-bin --bcwd ~/moteurs/sybil/sybil

import argparse
import math
import os
import queue
import subprocess
import sys
import threading
import time

import chess
import chess.pgn

# ---------------------------------------------------------------------------
# Processus moteur UCI : un fil de lecture pousse les lignes vers une file,
# ce qui permet d'attendre « bestmove » avec un délai réel.
# ---------------------------------------------------------------------------

class Moteur:
    def __init__(self, chemin, cwd, nom, options, journal):
        self.nom = nom
        self.file = queue.Queue()
        self.journal = journal
        err = open(journal, "w") if journal else subprocess.DEVNULL
        self.proc = subprocess.Popen(
            [chemin], cwd=cwd, text=True, bufsize=1,
            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=err,
        )
        self.mort = False
        self.lecteur = threading.Thread(target=self._lire, daemon=True)
        self.lecteur.start()
        self.envoyer("uci")
        self.attendre("uciok", 15.0)
        for (nom_opt, val) in options:
            self.envoyer("setoption name %s value %s" % (nom_opt, val))
        self.envoyer("isready")
        self.attendre("readyok", 15.0)

    def _lire(self):
        try:
            for ligne in self.proc.stdout:
                self.file.put(ligne.rstrip("\n"))
        except Exception:
            pass
        self.mort = True
        self.file.put("")  # réveille les attentes

    def envoyer(self, ligne):
        try:
            self.proc.stdin.write(ligne + "\n")
            self.proc.stdin.flush()
        except Exception:
            self.mort = True

    def attendre(self, motif, timeout):
        t0 = time.monotonic()
        vues = []
        while True:
            reste = timeout - (time.monotonic() - t0)
            if reste <= 0 or self.mort:
                raise TimeoutError("moteur %s : %s non reçu" % (self.nom, motif))
            try:
                ligne = self.file.get(timeout=reste)
            except queue.Empty:
                raise TimeoutError("moteur %s : %s non reçu" % (self.nom, motif))
            vues.append(ligne)
            if motif in ligne:
                return vues

    def coup(self, position, wtime, btime, winc, binc, blanc):
        """Envoie go avec l'horloge, renvoie (coup_uci, ms_ecoulees, infos)."""
        self.envoyer(position)
        if blanc:
            self.envoyer("go wtime %d btime %d winc %d binc %d"
                         % (wtime, btime, winc, binc))
        else:
            self.envoyer("go wtime %d btime %d winc %d binc %d"
                         % (wtime, btime, winc, binc))
        t0 = time.monotonic()
        infos = {}
        while True:
            reste = 60.0 - (time.monotonic() - t0)
            lignes = self.attendre("bestmove", reste)
            # la dernière ligne contient bestmove ; les précédentes des info
            for l in lignes:
                if l.startswith("info") and " pv " in l:
                    morceaux = l.split()
                    infos["profondeur"] = morceaux[morceaux.index("depth") + 1]
            ms = int((time.monotonic() - t0) * 1000)
            return lignes[-1].split()[1], ms, infos

    def quitter(self):
        try:
            self.envoyer("quit")
            self.proc.wait(timeout=2)
        except Exception:
            try:
                self.proc.kill()
            except Exception:
                pass

# ---------------------------------------------------------------------------
# Une partie arbitrée.
# ---------------------------------------------------------------------------

def jouer_partie(spec):
    """spec : dict avec les chemins, options et réglages. Renvoie un dict."""
    plaque = 300          # plafond de coups : nulle au-delà
    grace_ms = 120        # tolance au-delà de l'horloge avant forfait
    base = spec["base"]
    inc = spec["inc"]
    couleur_a_blanc = spec["a_blanc"]
    hist = []

    ja = spec.get("journal_a") or os.devnull
    jb = spec.get("journal_b") or os.devnull
    blanc = Moteur(spec["chemin_a"], spec["cwd_a"], "A", spec["opts_a"], ja)
    noir = Moteur(spec["chemin_b"], spec["cwd_b"], "B", spec["opts_b"], jb)
    # A a les blancs ou les noirs selon la couleur tirée : les processus
    # ci-dessus sont simplement les deux moteurs, l'attribution se fait ici
    if couleur_a_blanc:
        moteur_de = {True: blanc, False: noir}
    else:
        moteur_de = {True: noir, False: blanc}
    est_a = {c: (c == couleur_a_blanc) for c in (True, False)}

    ms_restants = {True: base, False: base}
    vainqueur = None  # True/False si forfait, None sinon
    raison = ""
    try:
        ech = chess.Board()
        nc = 0
        while nc < plaque and not ech.is_game_over() and vainqueur is None:
            trait_blanc = ech.turn == chess.WHITE
            m = moteur_de[trait_blanc]
            position = "position startpos moves %s" % " ".join(hist) if hist \
                else "position startpos"
            try:
                coup_txt, ms, _ = m.coup(
                    position,
                    ms_restants[True], ms_restants[False], inc, inc,
                    trait_blanc,
                )
            except (TimeoutError, IndexError) as err:
                raison = "panne %s" % ("A" if est_a[trait_blanc] else "B")
                vainqueur = not trait_blanc
                break
            # horloge
            ms_restants[trait_blanc] -= ms
            ms_restants[trait_blanc] += inc
            if os.environ.get("DEBUGHORLOGE"):
                print("    %s pense %d ms, reste B=%d N=%d (coup %d)"
                      % ("Blancs" if trait_blanc else "Noirs", ms,
                         ms_restants[True], ms_restants[False], nc), flush=True)
            if ms_restants[trait_blanc] < -grace_ms:
                raison = "temps %s" % ("A" if est_a[trait_blanc] else "B")
                vainqueur = not trait_blanc
                break
            coup = None
            try:
                coup = ech.parse_uci(coup_txt)
            except ValueError:
                pass
            if coup is None:
                raison = "coup illegal %s (%s)" % (
                    coup_txt, "A" if est_a[trait_blanc] else "B")
                vainqueur = not trait_blanc
                break
            ech.push(coup)
            hist.append(coup_txt)
            nc += 1

        if vainqueur is None:
            res = ech.outcome()
            if res is not None:
                raison = "terminal"
                if res.winner is None:
                    vainqueur = None  # nulle
                else:
                    vainqueur = res.winner == chess.WHITE
            else:
                raison = "plafond %d coups" % plaque
                vainqueur = None  # nulle
    finally:
        blanc.quitter()
        noir.quitter()

    # trace des parties anormales : coups + FEN + raison
    if spec.get("traces") and (raison.startswith("panne")
                               or raison.startswith("coup illegal")):
        try:
            import chess as _c
            fin = _c.Board()
            for mv in hist:
                fin.push_uci(mv)
            with open(spec["traces"], "w") as f:
                f.write("raison: %s\n" % raison)
                f.write("a_blanc: %s\n" % str(couleur_a_blanc))
                f.write("coups: %s\n" % " ".join(hist))
                f.write("fen: %s\n" % fin.fen())
        except Exception as e:
            with open(spec["traces"], "w") as f:
                f.write("trace incomplete (%s)\nraison: %s\n"
                        % (e, raison))

    if vainqueur is None:
        resultat_a = 0.5
    elif vainqueur == couleur_a_blanc:
        resultat_a = 1.0
    else:
        resultat_a = 0.0
    # PGN de contrôle : toutes les parties sont sauvegardées
    if spec.get("pgn"):
        try:
            partie = chess.pgn.Game()
            noeud = partie
            ech2 = chess.Board()
            for mv in hist:
                noeud = noeud.add_variation(ech2.parse_uci(mv))
                ech2.push_uci(mv)
            partie.headers["White"] = "A" if couleur_a_blanc else "B"
            partie.headers["Black"] = "B" if couleur_a_blanc else "A"
            partie.headers["Result"] = {
                1.0: "1-0", 0.0: "0-1", 0.5: "1/2-1/2"}[
                resultat_a if couleur_a_blanc else 1.0 - resultat_a]
            partie.headers["Comment"] = raison
            with open(spec["pgn"], "w") as f:
                print(partie, file=f, end="\n\n")
        except Exception:
            pass
    return {
        "a_blanc": couleur_a_blanc,
        "resultat_a": resultat_a,
        "raison": raison,
        "coups": len(hist),
    }

# ---------------------------------------------------------------------------
# Orchestration parallèle et agrégation.
# ---------------------------------------------------------------------------

def elo(score, n):
    """Différence d'Elo estimée (A - B) avec écart-type approximatif."""
    if score <= 0.0 or score >= 1.0:
        return float("inf"), float("inf")
    d = -400.0 * math.log10(1.0 / score - 1.0)
    var = (score * (1.0 - score) / n) if n else 1.0
    derive = 400.0 / (math.log(10) * score * (1.0 - score))
    ecart = derive * math.sqrt(var) if n else float("inf")
    return d, ecart

def main():
    p = argparse.ArgumentParser(description="Matchs UCI AntiSybilDark")
    p.add_argument("--games", type=int, default=40)
    p.add_argument("--base", type=int, default=300, help="ms de base")
    p.add_argument("--inc", type=int, default=50, help="ms d'incrément")
    p.add_argument("--threads", type=int, default=4)
    p.add_argument("--chemin-a", default=os.path.expanduser("~/moteurs/bin/antisibyldark"))
    p.add_argument("--cwd-a", default=os.path.expanduser("~/moteurs/bin"))
    p.add_argument("--chemin-b", default=os.path.expanduser("~/moteurs/sybil/sybil-bin"))
    p.add_argument("--cwd-b", default=os.path.expanduser("~/moteurs/sybil/sybil"))
    p.add_argument("--opt-a", action="append", default=[],
                   help="option UCI pour A sous la forme Nom=Valeur")
    p.add_argument("--opt-b", action="append", default=[],
                   help="option UCI pour B sous la forme Nom=Valeur")
    p.add_argument("--graine", type=int, default=42)
    p.add_argument("--traces", default=os.path.expanduser("~/moteurs/traces"),
                   help="dossier des journaux d'erreur et des pannes")
    args = p.parse_args()

    os.makedirs(args.traces, exist_ok=True)

    opts_a = [(o.split("=", 1)[0], o.split("=", 1)[1]) for o in args.opt_a]
    opts_b = [(o.split("=", 1)[0], o.split("=", 1)[1]) for o in args.opt_b]

    # alternance des couleurs : moitié A blancs, moitié A noirs, entrelacés
    couleurs = [True] * (args.games // 2) + [False] * (args.games - args.games // 2)

    specs = []
    for i, c in enumerate(couleurs):
        specs.append({
            "chemin_a": args.chemin_a, "cwd_a": args.cwd_a,
            "chemin_b": args.chemin_b, "cwd_b": args.cwd_b,
            "opts_a": opts_a, "opts_b": opts_b,
            "base": args.base, "inc": args.inc,
            "a_blanc": c,
            "journal_a": os.path.join(args.traces, "err_a_%03d.log" % i),
            "journal_b": os.path.join(args.traces, "err_b_%03d.log" % i),
            "traces": os.path.join(args.traces, "panne_%03d.txt" % i),
            "pgn": os.path.join(args.traces, "partie_%03d.pgn" % i),
        })

    resultats = []
    verrou = threading.Lock()
    fait = [0]

    def travailleur(file_specs):
        while True:
            try:
                spec = file_specs.get_nowait()
            except queue.Empty:
                return
            r = jouer_partie(spec)
            with verrou:
                resultats.append(r)
                fait[0] += 1
                g = r["resultat_a"]
                print("[%d/%d] %s %s (%s, %d coups)"
                      % (fait[0], args.games,
                         "A gagne" if g == 1.0 else ("B gagne" if g == 0.0 else "nulle"),
                         "en blancs" if r["a_blanc"] else "en noirs",
                         r["raison"], r["coups"]), flush=True)

    file_specs = queue.Queue()
    for s in specs:
        file_specs.put(s)

    fils = [threading.Thread(target=travailleur, args=(file_specs,))
            for _ in range(args.threads)]
    t0 = time.time()
    for f in fils:
        f.start()
    for f in fils:
        f.join()
    duree = time.time() - t0

    n = len(resultats)
    wins = sum(1 for r in resultats if r["resultat_a"] == 1.0)
    pertes = sum(1 for r in resultats if r["resultat_a"] == 0.0)
    nulles = n - wins - pertes
    score = (wins + 0.5 * nulles) / n if n else 0.0
    d, e = elo(score, n)
    print()
    print("=== BILAN (%d parties, TC %d+%d ms, %.1f s) ==="
          % (n, args.base, args.inc, duree))
    print("A (AntiSybilDark) : %d V / %d N / %d D  — score %.3f"
          % (wins, nulles, pertes, score))
    print("Elo A-B : %+.0f ± %.0f (1 sigma)" % (d, e))
    return 0

if __name__ == "__main__":
    sys.exit(main())
