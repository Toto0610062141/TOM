#!/usr/bin/env python3
"""Joueur automatique du jeu des allumettes (DR-10, 0.2 ; critère de sortie du jalon 0.2).

Compile examples/allumettes/main.tom avec tomc puis joue des parties en
dialoguant avec le binaire : lit chaque question, répond (coups valides et
invalides), vérifie le tas dessiné, le pourcentage restant et le vainqueur
(règle « le dernier qui prend perd »).

Usage : python3 scripts/joueur_allumettes.py <tomc> [--parties N] [--graine N]
Sortie : « joueur automatique : N parties, 0 échec » ; code 1 en cas d'échec.
"""
import codecs
import os
import random
import re
import select
import subprocess
import sys
import tempfile
import time

RACINE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(RACINE, "examples", "allumettes", "main.tom")
DELAI = 10.0  # secondes par attente

RE_RESTE = re.compile(r"Il reste (\d+) allumette\(s\)\. Combien en retirez-vous \(1 à (\d+)\) \? ")
RE_TAS = re.compile(r"\((\d+)\) = ([0-9.eE+-]+) %")
RE_ORDI = re.compile(r"L'ordinateur retire (\d+) allumette\(s\)\.")


class Echec(Exception):
    pass


class Dialogue:
    """Lecture incrémentale de la sortie d'un processus, par motif."""

    def __init__(self, proc):
        self.proc = proc
        self.fd = proc.stdout.fileno()
        self.dec = codecs.getincrementaldecoder("utf-8")()
        self.texte = ""
        self.cursor = 0  # tout ce qui précède est consommé

    def _lire(self, delai):
        fin = time.time() + delai
        while True:
            if self.proc.poll() is not None:
                try:
                    while True:
                        morceau = os.read(self.fd, 4096)
                        if not morceau:
                            break
                        self.texte += self.dec.decode(morceau)
                except OSError:
                    pass
                return False
            reste = fin - time.time()
            if reste <= 0:
                return False
            lisibles, _, _ = select.select([self.fd], [], [], reste)
            if lisibles:
                morceau = os.read(self.fd, 4096)
                if not morceau:
                    return False
                self.texte += self.dec.decode(morceau)
                return True

    def attendre(self, motif, delai=DELAI):
        """Attend motif dans le texte non consommé ; le consomme. False si
        fin de processus ou délai dépassé."""
        while True:
            i = self.texte.find(motif, self.cursor)
            if i >= 0:
                self.cursor = i + len(motif)
                return True
            if not self._lire(delai):
                # Le vidage final (processus terminé) a pu apporter le
                # motif : un dernier balayage avant d'abandonner, sinon
                # la dernière sortie du programme — typiquement le coup
                # final de l'ordinateur — est perdue sous charge.
                i = self.texte.find(motif, self.cursor)
                if i >= 0:
                    self.cursor = i + len(motif)
                    return True
                return False

    def attendre_fin(self, delai=DELAI):
        fin = time.time() + delai
        while self.proc.poll() is None and time.time() < fin:
            self._lire(max(0.0, fin - time.time()))
        if self.proc.poll() is None:
            return False
        self._lire(0.5)
        return True

    def envoyer(self, ligne):
        self.proc.stdin.write((ligne + "\n").encode("utf-8"))
        self.proc.stdin.flush()


def verifier_tas(dlg, initial, attendu, debut):
    """Vérifie la dernière ligne de tas lue depuis `debut`."""
    trouves = RE_TAS.findall(dlg.texte[debut:])
    if not trouves:
        raise Echec("aucune ligne de tas lue (tas attendu : %d)" % attendu)
    n, pct = int(trouves[-1][0]), float(trouves[-1][1])
    if n != attendu:
        raise Echec("tas dessiné %d, attendu %d" % (n, attendu))
    vise = 100.0 * attendu / initial
    if abs(pct - vise) > 1e-6:
        raise Echec("pourcentage %s, attendu %s" % (pct, vise))


def jouer(exe, graine, maximum, premier, rng):
    env = dict(os.environ, TOM_SEED=str(graine))
    proc = subprocess.Popen([exe, str(maximum), premier], stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    dlg = Dialogue(proc)
    try:
        # Tas initial : la ligne de tas précède l'annonce du premier joueur.
        if not dlg.attendre("Tas initial : "):
            raise Echec("pas de tas initial (sortie : %r)" % dlg.texte[:200])
        debut = dlg.cursor
        if not dlg.attendre("%"):
            raise Echec("pas de ligne de tas initial")
        trouves = RE_TAS.findall(dlg.texte[debut:])
        if not trouves:
            raise Echec("ligne de tas initial illisible")
        initial = int(trouves[0][0])
        if not 20 <= initial <= maximum:
            raise Echec("tas initial %d hors de [20, %d]" % (initial, maximum))
        tas = initial
        if premier == "humain":
            if not dlg.attendre("Vous commencez."):
                raise Echec("l'humain devait commencer")
        else:
            if not dlg.attendre("L'ordinateur commence."):
                raise Echec("l'ordinateur devait commencer")
        dernier = None  # "humain" ou "ordinateur" : qui a pris la dernière allumette
        marque = dlg.cursor

        # Ouverture de l'ordinateur quand il commence.
        if premier == "ordinateur":
            if not dlg.attendre("L'ordinateur retire "):
                raise Echec("l'ordinateur n'a pas ouvert (tas %d)" % tas)
            m = RE_ORDI.search(dlg.texte, marque)
            if not m:
                raise Echec("ligne d'ouverture de l'ordinateur illisible")
            pris = int(m.group(1))
            if not 1 <= pris <= min(3, tas):
                raise Echec("l'ordinateur retire %d (tas %d)" % (pris, tas))
            tas -= pris
            dernier = "ordinateur"
            debut = dlg.cursor
            if not dlg.attendre("%"):
                raise Echec("pas de ligne de tas après l'ouverture")
            verifier_tas(dlg, initial, tas, debut)
            marque = dlg.cursor
            if tas == 0:
                raise Echec("tas initial vidé par l'ouverture (tas %d)" % initial)

        while True:
            # Tour humain : attendre la question (ou la fin de partie si
            # l'ordinateur vient de prendre la dernière allumette).
            trouve = dlg.attendre("? ", DELAI)
            if not trouve:
                if proc.poll() is None:
                    raise Echec("pas de question et processus vivant (tas %d)" % tas)
                break
            m = RE_RESTE.search(dlg.texte, marque)
            if not m:
                raise Echec("question illisible : %r" % dlg.texte[marque:marque + 120])
            marque = dlg.cursor
            n, maxi = int(m.group(1)), int(m.group(2))
            if n != tas:
                raise Echec("question sur un tas de %d, attendu %d" % (n, tas))
            if maxi != min(3, tas):
                raise Echec("maximum annoncé %d, attendu %d" % (maxi, min(3, tas)))
            # Coup invalide de temps en temps, puis coup valide.
            if rng.random() < 0.5:
                invalide = rng.choice(["0", "4", "abc", "-1", ""])
                dlg.envoyer(invalide)
                if not dlg.attendre("Coup invalide"):
                    raise Echec("coup invalide %r non rejeté" % invalide)
                if not dlg.attendre("? ", DELAI):
                    raise Echec("pas de nouvelle question après le coup invalide")
                m = RE_RESTE.search(dlg.texte, marque)
                if not m or int(m.group(1)) != tas:
                    raise Echec("tas modifié par un coup invalide")
                marque = dlg.cursor
            coup = rng.randint(1, min(3, tas))
            dlg.envoyer(str(coup))
            tas -= coup
            dernier = "humain"
            if tas == 0:
                break
            # Tour ordinateur : attendre sa ligne et le tas dessiné.
            if not dlg.attendre("L'ordinateur retire "):
                if proc.poll() is not None:
                    raise Echec("fin inattendue après le coup humain (tas %d)" % tas)
                raise Echec("l'ordinateur n'a pas joué (tas %d)" % tas)
            m = RE_ORDI.search(dlg.texte, marque)
            if not m:
                raise Echec("ligne de l'ordinateur illisible")
            marque = dlg.cursor
            pris = int(m.group(1))
            if not 1 <= pris <= min(3, tas):
                raise Echec("l'ordinateur retire %d (tas %d)" % (pris, tas))
            tas -= pris
            dernier = "ordinateur"
            debut = dlg.cursor
            if not dlg.attendre("%"):
                raise Echec("pas de ligne de tas après le coup de l'ordinateur")
            verifier_tas(dlg, initial, tas, debut)
            marque = dlg.cursor
            if tas == 0:
                break

        if not dlg.attendre_fin():
            proc.kill()
            raise Echec("le processus ne s'est pas terminé")
        if proc.returncode != 0:
            raise Echec("code de sortie %d (stderr : %r)"
                        % (proc.returncode, proc.stderr.read().decode("utf-8", "replace")[:300]))
        if dernier == "humain":
            if "l'ordinateur gagne." not in dlg.texte:
                raise Echec("vainqueur attendu : l'ordinateur (dernier coup humain)")
        elif dernier == "ordinateur":
            if "vous gagnez !" not in dlg.texte:
                raise Echec("vainqueur attendu : vous (dernier coup ordinateur)")
        else:
            raise Echec("aucun coup joué")
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()


def main(argv):
    tomc = argv[1] if len(argv) > 1 else os.path.join(RACINE, "build", "tomc")
    parties = 20
    graine = 1
    i = 2
    while i < len(argv):
        if argv[i] == "--parties" and i + 1 < len(argv):
            parties = int(argv[i + 1])
            i += 2
        elif argv[i] == "--graine" and i + 1 < len(argv):
            graine = int(argv[i + 1])
            i += 2
        else:
            print("usage : joueur_allumettes.py <tomc> [--parties N] [--graine N]",
                  file=sys.stderr)
            return 2
    with tempfile.TemporaryDirectory(prefix="tom-allumettes-") as tmp:
        exe = os.path.join(tmp, "allumettes")
        construit = subprocess.run([tomc, "build", SOURCE, "-o", exe],
                                   capture_output=True, text=True)
        if construit.returncode != 0:
            print("joueur automatique : compilation impossible :\n%s"
                  % construit.stderr, file=sys.stderr)
            return 1
        rng = random.Random(graine)
        echecs = 0
        for k in range(parties):
            maximum = rng.choice([20, 30, 50])
            premier = "humain" if k % 2 == 0 else "ordinateur"
            try:
                jouer(exe, graine + k, maximum, premier, rng)
            except Echec as e:
                echecs += 1
                print("joueur automatique : partie %d (graine %d, maximum %d, %s) : ÉCHEC : %s"
                      % (k + 1, graine + k, maximum, premier, e), file=sys.stderr)
        print("joueur automatique : %d parties, %d échec(s)" % (parties, echecs))
        return 1 if echecs else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
