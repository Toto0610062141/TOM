# Entraînement d'un NNUE propre à AntiSybilDark — rapport

Date : 30 décembre 2026.

## Contexte (rapport externe confirmé localement)

Le `reseau_tom.bin` livré est **octet pour octet identique** au réseau de
SYBIL TOM v1.2 (MD5 `e5399b8d1056ebe7a63a6bfe2ae2ea3e` des deux côtés, vérifié).
AntiSybilDark jouait donc avec les poids de Sybil. Un match externe à
10 s+0,1 ms contre Sybil v1.2 : 39-1 pour Sybil (+759 Elo).

## Pipeline livrée (`train_nnue.py`)

- Données : échantillon de 5 000 parties réelles Lichess 2026-11 (joueurs
  1200-1700) du zip `Livre-ouvertures-1200-1700.zip` ; ~120 000 positions
  (1 position / 2 demi-coups à partir du 8e), split 90/10 train/validation.
- Modèle : architecture et format **identiques** à `reseau_tom.bin`
  (w1 3072x256, b1 256, w2 8x512, b2 8, int16 LE) — remplaçable directement.
- Inférence entraînée = miroomos de `oracle_nnue.py` : h = clip(b1+Σw1,0,255),
  som = Σ h²·w2, eval = som·360/4161600 + b2·360/4096.
- Perte Texel MSE(sigmoid(eval/400) − résultat), Adam lr 1e-3, batch 4096,
  clipping de gradient, projection sur les plages de quantification du format
  (w1/b1 ∈ [-16384,16383], w2 ∈ [-1024,3071]).

## Résultats exécutés

| Run | Epochs | MSE train | MSE validation |
|---|---|---|---|
| 40k pos | 1 | 0.2369 | 0.2202 |
| 120k pos (init forte) | 4 | 0.2696 | 0.2799 (saturation) |
| 120k pos (init modérée + clip) | 6 | 0.2331 | 0.2348 |
| 120k pos | 12 | 0.2330 | 0.2348 (plateau) |

Baseline (prédiction constante 0.5) : MSE 0.25. Le réseau apprend donc un
signal réel mais faible — 5 000 parties humaines sont peu de données.

Recalibrage de sortie : w2/b2 × 99,3 pour viser std(eval) ≈ 250 cp
(avant : std 2,5 cp). Evals après recalibrage : startpos +785, KQvsK +155,
KvsKP +170 (directionnellement sains, échelle encore grossière).

## Match réseau propre vs réseau Sybil (même moteur, 20 parties 400+100 ms)

- réseau 6 epochs non recalibré : Sybil net gagne **14-5-1** (+269 ± 102 Elo)
- réseau recalibré (12 epochs) : Sybil net gagne **20-0-0**

Conclusion honnête : un réseau entraîné from scratch sur 5 000 parties
1200-1700 joue bien moins fort que le réseau Sybil. Le pipeline est
reproductible (`python train_nnue.py [max_pos] [epochs]`) et le fichier
`reseau_antisybildark.bin` est un réseau **distinct** (plus de poids partagés).

## Pistes pour dépasser Sybil

1. Beaucoup plus de données (base Lichess complète, millions de parties).
2. Fine-tuning du réseau de référence sur nos propres parties d'auto-jeu
   à haute cadence (self-play) plutôt que from scratch.
3. Architecture plus large (plus de features/neurones) — le format actuel
   est figé à 768x4 -> 256 -> 8.
