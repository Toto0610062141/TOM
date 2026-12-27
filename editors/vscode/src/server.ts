// Serveur de langage TOM : autocomplétion, survol, symboles de document
// et diagnostics via « tomc check --format json ».
// Les données (mots-clés, prélude, std.*) viennent de src/tom-data.ts.

import * as child_process from "child_process";
import * as fs from "fs";
import * as path from "path";
import {
    createConnection, TextDocuments, ProposedFeatures,
    TextDocumentSyncKind, CompletionItem, CompletionItemKind, InsertTextFormat,
    Hover, MarkupContent, DocumentSymbol, SymbolKind, Diagnostic, DiagnosticSeverity,
    Position, Range, CompletionParams,
} from "vscode-languageserver/node";
import { TextDocument } from "vscode-languageserver-textdocument";
import { MOTS_CLES, PRELUDE, MODULES_STD, TomSignature, TomModuleStd } from "./tom-data";

const connection = createConnection(ProposedFeatures.all);
const documents = new TextDocuments(TextDocument);

// --- Configuration (tirée du client à chaque changement) ---

interface ConfigServeur {
    tomcPath: string;
    checkOnSave: boolean;
}

let config: ConfigServeur = { tomcPath: "tomc", checkOnSave: true };

async function relireConfiguration(): Promise<void> {
    const c = await connection.workspace.getConfiguration("tom");
    config = {
        tomcPath: c?.tomcPath ?? "tomc",
        checkOnSave: c?.checkOnSave ?? true,
    };
}

connection.onInitialize(() => {
    void relireConfiguration();
    return {
        capabilities: {
            textDocumentSync: TextDocumentSyncKind.Full,
            completionProvider: { triggerCharacters: ["."] },
            hoverProvider: true,
            documentSymbolProvider: true,
        },
    };
});

connection.onDidChangeConfiguration(() => void relireConfiguration());
documents.listen(connection);

// --- Analyse légère du texte source ---

interface DefDoc {
    readonly nom: string;
    readonly sig: string;
}

/** Regex des définitions de fonctions : « pub pure def nom(params) -> Ret ». */
const RE_DEF = /^(?:pub\s+)?(?:pure\s+)?def\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(([^)]*)\)\s*(?:->\s*(.+?))?\s*(?:#.*)?$/;
const RE_STRUCT = /^(?:pub\s+)?(?:struct|enum)\s+([A-Za-z_][A-Za-z0-9_]*)/;
const RE_TRAIT = /^(?:pub\s+)?trait\s+([A-Za-z_][A-Za-z0-9_]*)/;
const RE_IMPORT = /^import\s+([A-Za-z0-9_.]+)/;

/** Fonctions déclarées dans un texte TOM (les struct/enum/trait sont analysés à part). */
function parserDefs(text: string): DefDoc[] {
    const defs: DefDoc[] = [];
    for (const ligne of text.split(/\r?\n/)) {
        const m = RE_DEF.exec(ligne.trim());
        if (m) {
            const sig = `${m[1]}(${m[2].trim()})${m[3] ? " -> " + m[3].trim() : ""}`;
            defs.push({ nom: m[1], sig });
        }
    }
    return defs;
}

/** Décompte de motifs « prefix. » dans les lignes import. */
function importsDuDocument(text: string): string[] {
    const prefixes: string[] = [];
    for (const ligne of text.split(/\r?\n/)) {
        const m = RE_IMPORT.exec(ligne.trim());
        if (m) prefixes.push(m[1]);
    }
    return prefixes;
}

// --- Découpage des signatures « nom[T](params) -> Ret » ---

interface SignatureDecoupee {
    nom: string;
    generiques: string;      // « T, U » ou vide
    params: string[];        // paramètres au niveau supérieur
    retour: string;
}

/** Découpe les paramètres en respectant les crochets et parenthèses imbriqués. */
function couperParams(interieur: string): string[] {
    const params: string[] = [];
    let profondeur = 0;
    let courant = "";
    for (const c of interieur) {
        if (c === "[" || c === "(") profondeur++;
        if (c === "]" || c === ")") profondeur--;
        if (c === "," && profondeur === 0) {
            params.push(courant.trim());
            courant = "";
        } else {
            courant += c;
        }
    }
    if (courant.trim().length > 0) params.push(courant.trim());
    return params;
}

function decouperSignature(sig: string): SignatureDecoupee | null {
    // Forme : nom[génériques](params) -> Ret — les bornes « [T: X] » restent dans génériques.
    const m = /^([A-Za-z_][A-Za-z0-9_]*)(?:\[([^\]]*)\])?\s*\((.*)\)\s*(?:->\s*(.+))?$/.exec(sig);
    if (!m) return null;
    return { nom: m[1], generiques: (m[2] ?? "").trim(), params: couperParams(m[3] ?? ""), retour: (m[4] ?? "").trim() };
}

/** Extrait un nom d'argument lisible d'un type de paramètre (« x: T » → « x », « Array[T] » → « t »). */
function nomArgument(param: string, index: number): string {
    const nomme = /^([A-Za-z_][A-Za-z0-9_]*)\s*:/.exec(param);
    if (nomme) return nomme[1];
    const premierType = /[A-Za-z_][A-Za-z0-9_]*/.exec(param);
    if (premierType) return premierType[0].toLowerCase();
    return `arg${index + 1}`;
}

/** Construit un extrait de complétion (snippet) depuis une signature. */
function extraitDeSignature(sig: string): string {
    const d = decouperSignature(sig);
    if (!d) return sig;
    let morceau = d.nom;
    let n = 1;
    if (d.generiques.length > 0) morceau += `[\${${n++}:${d.generiques}}]`;
    morceau += "(";
    d.params.forEach((p, i) => {
        if (i > 0) morceau += ", ";
        morceau += `\${${n++}:${nomArgument(p, i)}}`;
    });
    morceau += ")";
    return morceau;
}

// --- Complétion ---

/** Modules std.* indexés par préfixe (« text » → module std.text). */
const STD_PAR_PREFIXE = new Map<string, TomModuleStd>(MODULES_STD.map((m) => [m.prefixe, m]));

/** Fonctions du prélude indexées par nom. */
const PRELUDE_PAR_NOM = new Map<string, TomSignature>(PRELUDE.map((f) => [nomDeSignature(f.sig), f]));

function nomDeSignature(sig: string): string {
    return /^([A-Za-z_][A-Za-z0-9_]*)/.exec(sig)?.[1] ?? sig;
}

function itemDeSignature(f: TomSignature): CompletionItem {
    return {
        label: nomDeSignature(f.sig),
        kind: CompletionItemKind.Function,
        detail: f.sig,
        documentation: { kind: "markdown", value: `Fonction du ${f.origine}.\n\n\`\`\`tom\n${f.sig}\n\`\`\`` } as MarkupContent,
        insertText: extraitDeSignature(f.sig),
        insertTextFormat: InsertTextFormat.Snippet,
    };
}

/** Module TOM local (fichier .tom du même répertoire) : ses définitions. */
function defsModuleLocal(prefixe: string, dirDocument: string): TomSignature[] {
    const fichier = path.join(dirDocument, `${prefixe}.tom`);
    try {
        const texte = fs.readFileSync(fichier, "utf8");
        return parserDefs(texte).map((d) => ({ sig: d.sig, origine: `module ${prefixe}` }));
    } catch {
        return [];
    }
}

connection.onCompletion((params: CompletionParams): CompletionItem[] => {
    const doc = documents.get(params.textDocument.uri);
    if (!doc) return [];

    const ligne = doc.getText(Range.create(params.position, Position.create(params.position.line, 5_000_000)));
    const avant = ligne.substring(0, params.position.character);
    const dirDocument = path.dirname(cheminDeUri(doc.uri));

    // 1) Après « import  » : noms de modules (std.* et fichiers .tom locaux).
    if (/^\s*import\s*$/.test(avant)) {
        const items: CompletionItem[] = MODULES_STD.map((m) => ({
            label: m.import,
            kind: CompletionItemKind.Module,
            detail: `Module standard (${m.prefixe}.* : ${m.fonctions.length} fonctions)`,
        }));
        try {
            const locaux = fs.readdirSync(dirDocument)
                .filter((f) => f.endsWith(".tom"))
                .map((f) => f.slice(0, -".tom".length));
            for (const nom of locaux) {
                items.push({ label: nom, kind: CompletionItemKind.Module, detail: "Module local" });
            }
        } catch {
            // répertoire illisible : on ne propose que std.*
        }
        return items;
    }

    // 2) Après « prefix. » : fonctions du module (std.* ou local).
    const mQualif = /([A-Za-z_][A-Za-z0-9_]*)\.\s*$/.exec(avant);
    if (mQualif) {
        const prefixe = mQualif[1];
        const std = STD_PAR_PREFIXE.get(prefixe);
        if (std) return std.fonctions.map(itemDeSignature);
        return defsModuleLocal(prefixe, dirDocument).map(itemDeSignature);
    }

    // 3) Contexte par défaut : mots-clés, types, prélude et définitions du fichier.
    const items: CompletionItem[] = [];

    for (const mc of MOTS_CLES) {
        items.push({
            label: mc.mot,
            kind: CompletionItemKind.Keyword,
            detail: `Mot-clé TOM (${mc.sorte})`,
        });
    }

    // Définitions du document courant d'abord (usage le plus fréquent).
    const texte = doc.getText();
    const defs = parserDefs(texte);
    const nomsVus = new Set<string>();
    for (const d of defs) {
        nomsVus.add(d.nom);
        items.push({
            label: d.nom,
            kind: CompletionItemKind.Function,
            detail: d.sig,
            insertText: extraitDeSignature(d.sig),
            insertTextFormat: InsertTextFormat.Snippet,
        });
    }

    for (const f of PRELUDE) {
        const nom = nomDeSignature(f.sig);
        if (!nomsVus.has(nom)) items.push(itemDeSignature(f));
    }

    // Préfixes de modules importés (pour écrire « text.vers_chaine »).
    for (const imp of importsDuDocument(texte)) {
        const prefixe = imp.split(".").pop() ?? "";
        if (!prefixe) continue;
        items.push({
            label: prefixe,
            kind: CompletionItemKind.Module,
            detail: `Module ${imp}`,
        });
    }

    return items;
});

// --- Survol ---

connection.onHover((params): Hover | null => {
    const doc = documents.get(params.textDocument.uri);
    if (!doc) return null;

    // Mot sous le curseur (préfixe qualifié compris : « text.vers_chaine »).
    const ligneDebut = Position.create(params.position.line, 0);
    const ligneTexte = doc.getText(Range.create(ligneDebut, Position.create(params.position.line, 5_000_000)));
    const offset = params.position.character;
    const mMot = /([A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*)?)/g;
    let trouve: string | null = null;
    let match: RegExpExecArray | null;
    while ((match = mMot.exec(ligneTexte)) !== null) {
        if (offset >= match.index && offset <= match.index + match[0].length) {
            trouve = match[0];
            break;
        }
    }
    if (!trouve) return null;

    // Qualifié : chercher dans le module std correspondant.
    const mQualifie = /^([A-Za-z_][A-Za-z0-9_]*)\.([A-Za-z_][A-Za-z0-9_]*)$/.exec(trouve);
    if (mQualifie) {
        const std = STD_PAR_PREFIXE.get(mQualifie[1]);
        const f = std?.fonctions.find((x) => nomDeSignature(x.sig) === mQualifie[2]);
        if (f) {
            return { contents: { kind: "markdown", value: `Fonction du module ${f.origine} :\n\n\`\`\`tom\n${f.sig}\n\`\`\`` } };
        }
        return null;
    }

    // Simple : prélude, ou définition locale.
    const prelude = PRELUDE_PAR_NOM.get(trouve);
    if (prelude) {
        return { contents: { kind: "markdown", value: `Fonction du prélude (sans import) :\n\n\`\`\`tom\n${prelude.sig}\n\`\`\`` } };
    }
    const locale = parserDefs(doc.getText()).find((d) => d.nom === trouve);
    if (locale) {
        return { contents: { kind: "markdown", value: `Définition de ce fichier :\n\n\`\`\`tom\n${locale.sig}\n\`\`\`` } };
    }
    return null;
});

// --- Symboles de document (plan du fichier) ---

connection.onDocumentSymbol((params): DocumentSymbol[] => {
    const doc = documents.get(params.textDocument.uri);
    if (!doc) return [];

    const symboles: DocumentSymbol[] = [];
    const lignes = doc.getText().split(/\r?\n/);
    lignes.forEach((ligneBrute, numero) => {
        const ligne = ligneBrute.trim();
        const plage = (debut: number, fin: number): Range =>
            Range.create(Position.create(numero, debut), Position.create(numero, Math.max(fin, debut + 1)));
        const debut = ligneBrute.indexOf(ligne);

        let m = RE_DEF.exec(ligne);
        if (m) {
            symboles.push({
                name: m[1], kind: SymbolKind.Function,
                range: plage(debut, ligneBrute.length), selectionRange: plage(debut + m[0].indexOf(m[1]), debut + m[0].indexOf(m[1]) + m[1].length),
            });
            return;
        }
        m = RE_STRUCT.exec(ligne);
        if (m) {
            symboles.push({
                name: m[1], kind: SymbolKind.Struct,
                range: plage(debut, ligneBrute.length), selectionRange: plage(debut + m[0].indexOf(m[1]), debut + m[0].indexOf(m[1]) + m[1].length),
            });
            return;
        }
        m = RE_TRAIT.exec(ligne);
        if (m) {
            symboles.push({
                name: m[1], kind: SymbolKind.Interface,
                range: plage(debut, ligneBrute.length), selectionRange: plage(debut + m[0].indexOf(m[1]), debut + m[0].indexOf(m[1]) + m[1].length),
            });
        }
    });
    return symboles;
});

// --- Diagnostics : « tomc check <fichier> --format json » ---

interface DiagTomc {
    severity: "error" | "warning";
    code: string;
    message: string;
    primary: { file: string; line: number; column: number; offset: number; end: number };
    help?: string;
}

/** Position LSP depuis un décalage OCTET du fichier sur disque (colonnes UTF-16). */
function positionOctet(contenu: Buffer, cible: number): Position {
    let numeroLigne = 0;
    let debutLigne = 0;
    for (let i = 0; i < contenu.length; i++) {
        if (contenu[i] === 0x0a) {
            if (i >= cible) break;
            numeroLigne++;
            debutLigne = i + 1;
        }
    }
    const bout = contenu.subarray(debutLigne, Math.min(cible, contenu.length));
    const texteLigne = bout.toString("utf8").replace(/\r$/, "");
    return Position.create(numeroLigne, texteLigne.length);
}

/** Chemin de fichier depuis une URI « file:///… » (déchargement des %XX). */
function cheminDeUri(uri: string): string {
    const brut = uri.replace(/^file:\/\/\//, "").replace(/^file:\/\//, "");
    try {
        return decodeURIComponent(brut);
    } catch {
        return brut;
    }
}

let verrou: Promise<void> = Promise.resolve();

/** Lance tomc check sur le fichier (sur disque) et publie les diagnostics. */
function verifierDocument(uri: string): void {
    // Un seul tomc à la fois ; la dernière demande gagne.
    verrou = verrou.then(() => new Promise<void>((resoudre) => {
        if (!config.checkOnSave) {
            connection.sendDiagnostics({ uri, diagnostics: [] });
            resoudre();
            return;
        }
        const fichier = cheminDeUri(uri);
        const args = ["check", fichier, "--format", "json"];
        child_process.execFile(config.tomcPath, args, { cwd: path.dirname(fichier), timeout: 30_000 }, (erreur, stdout) => {
            const diagnostics: Diagnostic[] = [];
            const enoent = (erreur as NodeJS.ErrnoException | undefined)?.code === "ENOENT";
            if (enoent) {
                connection.console.warn(
                    `tomc introuvable (${config.tomcPath}) — régler « tom.tomcPath » pour activer les diagnostics.`);
            } else {
                const sortie = (erreur as { stdout?: string } | null)?.stdout ?? stdout;
                let contenu: Buffer | null = null;
                try {
                    contenu = fs.readFileSync(fichier);
                } catch {
                    contenu = null;
                }
                try {
                    const liste = JSON.parse(sortie) as DiagTomc[];
                    for (const d of liste) {
                        let plage: Range;
                        if (contenu) {
                            const debut = positionOctet(contenu, d.primary.offset);
                            const fin = positionOctet(contenu, Math.max(d.primary.end, d.primary.offset + 1));
                            plage = Range.create(debut, fin.line === debut.line && fin.character <= debut.character
                                ? Position.create(debut.line, debut.character + 1)
                                : fin);
                        } else {
                            plage = Range.create(Math.max(d.primary.line - 1, 0), Math.max(d.primary.column - 1, 0),
                                Math.max(d.primary.line - 1, 0), Math.max(d.primary.column, 1));
                        }
                        diagnostics.push({
                            range: plage,
                            severity: d.severity === "error" ? DiagnosticSeverity.Error : DiagnosticSeverity.Warning,
                            code: d.code,
                            source: "tomc",
                            message: d.help ? `${d.message}\n\nAide : ${d.help}` : d.message,
                        });
                    }
                } catch {
                    // Sortie non JSON (erreur d'usage…) : pas de diagnostic ici.
                }
            }
            connection.sendDiagnostics({ uri, diagnostics });
            resoudre();
        });
    })).catch(() => undefined);
}

documents.onDidSave((e) => verifierDocument(e.document.uri));
documents.onDidOpen((e) => verifierDocument(e.document.uri));

connection.listen();
