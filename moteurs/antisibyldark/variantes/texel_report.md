# Rapport Texel — AntiSybilDark phase 5
Positions : 249 (train 199 / validation 50), résultats 1/0.5/0.
Échelle optimale k = 1200 cp (sigmoïde(eval/k) ~ résultat).
| Poids | valeur ajustée |
|---|---|
| Simplif | 96 |
| Securite | 0 |
| Initiative | 96 |
| Structure | -96 |
| Tactique | 96 |

MSE train : base 0.0755 -> ajusté 0.0711 ; validation : base 0.0805 -> ajusté 0.0766.

(Interprétation : MSE proche de 0.25 = aucune information ; plus bas = meilleure corrélation eval/résultat.)
