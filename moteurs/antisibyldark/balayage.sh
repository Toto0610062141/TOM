#!/bin/bash
# Balayage des paramètres sur le banc (format Nom=Valeur UCI).
cd /mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark
bash banc.sh defaut
bash banc.sh LMRBase896 LMRBase=896
bash banc.sh FutMargin200 FutMargin=200
bash banc.sh LMPBase8 LMPBase=8
bash banc.sh RFPMargin120 RFPMargin=120
bash banc.sh Aspi20 Aspi=20
bash banc.sh SEESeuil40 SEESeuil=40
bash banc.sh CorrPoids0 CorrPoids=0
