#!/usr/bin/env python3
# serveur_essai.py — faux serveur au format OpenAI, pour les tests de ChatIA.
#
# Aucune clé, aucun réseau : il imite un fournisseur (POST /chat/completions
# en flux SSE, GET /models) afin de vérifier le client TOM et la couche
# réseau C sans dépendre d'un vrai service. Trois scénarios :
#   python3 serveur_essai.py 8765              → réponse normale
#   python3 serveur_essai.py 8765 --erreur 429 → limite gratuite atteinte
#   python3 serveur_essai.py 8765 --lent       → jetons espacés de 200 ms
#   python3 serveur_essai.py 8765 --coupe      → flux interrompu sans [DONE]
#
# Chaque réponse ferme la connexion (« Connection: close ») et le serveur
# est multi-fils : plusieurs requêtes d'affilée (la vérification enchaîne
# un flux puis une liste de modèles) ne doivent pas se bloquer entre elles,
# sinon le symptôme ressemblerait à un bug du client.
import json
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

MODELE = "openai-fast"
REPONSE = ["Bonjour", " !", " Je", " suis", " un", " serveur", " de", " test", "."]


class Handler(BaseHTTPRequestHandler):
    protocole = "HTTP/1.1"
    mode = "normal"
    limite = 429

    def log_message(self, *args):  # silence
        pass

    def _json(self, code, charge, entetes=None):
        corps = json.dumps(charge).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(corps)))
        self.send_header("Connection", "close")
        for cle, valeur in (entetes or {}).items():
            self.send_header(cle, valeur)
        self.end_headers()
        self.wfile.write(corps)

    def do_GET(self):
        if self.path.endswith("/models"):
            self._json(200, {"data": [{"id": MODELE}, {"id": "embed-texte"},
                                      {"id": "models/gemini-3.8-flash"}]})
            return
        self._json(404, {"error": {"message": "inconnu"}})

    def do_POST(self):
        longueur = int(self.headers.get("Content-Length", "0"))
        corps = self.rfile.read(longueur).decode("utf-8", "replace")
        try:
            demande = json.loads(corps)
        except ValueError:
            self._json(400, {"error": {"message": "corps illisible"}})
            return
        if self.mode == "erreur":
            self._json(self.limite, {"error": {"message": "Rate limit exceeded, try again in 42s"}},
                       {"Retry-After": "42"})
            return
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream; charset=utf-8")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Transfer-Encoding", "chunked")
        self.send_header("Connection", "close")
        self.end_headers()

        def envoyer(texte):
            donnees = texte.encode("utf-8")
            self.wfile.write(b"%x\r\n" % len(donnees) + donnees + b"\r\n")
            self.wfile.flush()

        envoyer(": ouverture\n\n")
        for i, morceau in enumerate(REPONSE):
            if morceau == " ":
                continue
            charge = {"id": "essai", "model": demande.get("model", MODELE),
                      "choices": [{"index": 0, "delta": {"content": morceau},
                                   "finish_reason": None}]}
            envoyer("data: " + json.dumps(charge) + "\n\n")
            if self.mode == "lent":
                time.sleep(0.2)
            if self.mode == "coupe" and i == 2:
                self.wfile.flush()
                self.close_connection = True
                return
        fin = {"id": "essai", "choices": [{"index": 0, "delta": {}, "finish_reason": "stop"}]}
        envoyer("data: " + json.dumps(fin) + "\n\n")
        envoyer("data: [DONE]\n\n")
        self.wfile.write(b"0\r\n\r\n")
        self.wfile.flush()
        self.close_connection = True


def main():
    port = 8765
    mode = "normal"
    limite = 429
    for a in sys.argv[1:]:
        if a.isdigit():
            port = int(a)
        elif a == "--lent":
            mode = "lent"
        elif a == "--coupe":
            mode = "coupe"
        elif a == "--erreur":
            mode = "erreur"
        elif a.startswith("--code="):
            limite = int(a.split("=")[1])
    Handler.mode = mode
    Handler.limite = limite
    serveur = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    serveur.daemon_threads = True
    print("serveur d'essai sur http://127.0.0.1:%d (mode %s)" % (port, mode), flush=True)
    serveur.serve_forever()


if __name__ == "__main__":
    main()
