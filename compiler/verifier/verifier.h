/* TOM — passe 5 : vérificateur de contrats (DR-08, 0.4).
 * Produit une obligation par clause de contrat (requires/ensures) et par
 * fonction, avec le statut PROVED / RUNTIME_CHECKED / UNKNOWN / FAILED
 * (spec/contracts.toml §5-§6). Le prouveur est sûr et limité :
 * R1 (constantes Int/UInt/Bool), R2 (intervalles sur Int, expressions
 * linéaires ; multiplication par une constante admise depuis la 1.2,
 * OD-096), R3 (conditions d'un `if` englobant, par sortie), R4
 * (intervalles compositionnels, 1.2, OD-096). En 0.4,
 * UNKNOWN n'est jamais produit : toute obligation non prouvée et non
 * réfutée est RUNTIME_CHECKED (vérifiée à l'exécution). PROVED ne
 * supprime pas le contrôle à l'exécution. FAILED est signalé par
 * l'avertissement non bloquant TOM-VERIFY-002.
 * La passe produit aussi l'analyse PGO (spec/pgo.md, 1.2, OD-096) :
 * pour chaque opération arithmétique entière du corps des fonctions,
 * des zêtas et des lambdas, `pgo.by_node[id]` indique si l'absence de
 * débordement (et, pour / et %, de division par zéro) est prouvée au
 * point d'évaluation. L'analyse ne produit aucun diagnostic et ne
 * modifie aucun statut d'obligation. */
#ifndef TOM_VERIFIER_H
#define TOM_VERIFIER_H

#include <stddef.h>

#include "../resolver/resolver.h"
#include "../typecheck/typecheck.h"

typedef enum { TOM_PROOF_PROVED, TOM_PROOF_RUNTIME_CHECKED, TOM_PROOF_UNKNOWN, TOM_PROOF_FAILED } TomProofStatus;

typedef struct {
    const TomNode *fn;      /* fonction (TOM_N_FUNC) */
    const TomNode *clause;  /* clause (TOM_N_CONTRACT) ; token = mot-clé */
    bool is_requires;
    TomProofStatus status;
    char level[3];          /* "P0".."P5" */
    char rules[16];         /* "R1", "R1,R2", "" si aucune */
    char reason[256];       /* "" si RUNTIME_CHECKED */
    char *clause_text;      /* texte source de la clause (alloué) */
} TomObligation;

/* Analyse PGO (spec/pgo.md §2-§3) : résultat par nœud d'opération. */
typedef struct {
    bool *by_node;      /* nnodes entrées ; by_node[id] = true si l'opération de ce nœud est prouvée (spec/pgo.md §2) */
    size_t nnodes;
    size_t total_ops;   /* opérations candidates examinées (passes de marquage seulement) */
    size_t proven_ops;  /* opérations prouvées */
} TomPgoInfo;

typedef struct TomVerification {
    TomObligation *items;
    size_t count, cap;
    size_t obligations; /* == count */
    TomPgoInfo pgo;
} TomVerification;

/* Vrai si l'opération portée par le nœud `node_id` est prouvée au sens
 * de spec/pgo.md §2. Faux pour tout nœud hors plage ou non candidat. */
bool tom_pgo_proven(const TomVerification *v, uint32_t node_id);

/* Passe 5 : produit les obligations et, pour chaque obligation FAILED,
 * l'avertissement TOM-VERIFY-002. `src`/`src_len` servent à extraire le
 * texte source des clauses ; `file` est le nom affiché dans le rapport.
 * Renvoie 1 (la passe n'échoue jamais : FAILED est un avertissement). */
int tom_verify(const TomAst *ast, const TomResolution *res, const TomTypes *types,
               const unsigned char *src, size_t src_len, const char *file,
               TomVerification *out, TomDiagList *diags);

void tom_verification_free(TomVerification *v);

#endif
