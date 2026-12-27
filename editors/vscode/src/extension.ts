// Extension VSCode pour le langage TOM : client du serveur de langage,
// commandes de compilation/exécution et tâches tomc avec problem matcher.

import * as vscode from "vscode";
import * as path from "path";
import {
    LanguageClient, LanguageClientOptions, ServerOptions, TransportKind,
} from "vscode-languageclient/node";
import { execFile } from "child_process";

let client: LanguageClient | undefined;

/** Configuration « tom.* » du workspace. */
function config(): vscode.WorkspaceConfiguration {
    return vscode.workspace.getConfiguration("tom");
}

/** Extrait un TextDocument TOM depuis l'éditeur actif (ou échoue proprement). */
async function documentTomActif(): Promise<vscode.TextDocument | undefined> {
    const editeur = vscode.window.activeTextEditor;
    if (editeur && editeur.document.languageId === "tom") return editeur.document;
    const docs = vscode.workspace.textDocuments.filter((d) => d.languageId === "tom");
    if (docs.length === 1) return docs[0];
    await vscode.window.showErrorMessage("Ouvrez d'abord un fichier .tom.");
    return undefined;
}

/** Citage pour une ligne de commande dans le terminal intégré. */
function citer(s: string): string {
    return `"${s.replace(/"/g, '""')}"`;
}

// --- Problem matcher : format humain de tomc ---
// « fichier:ligne:colonne: erreur[TOM-XXX-NNN]: message »
// (Le mot de sévérité français n'est pas reconnu par VSCode : tout y
// apparaît comme erreur. Les sévérités exactes viennent du serveur de
// langage, qui consomme le format JSON.)

const MATCHER_TOMC: vscode.ProblemMatcher = {
    owner: "tom",
    fileLocation: ["autoDetect"],
    severity: "error",
    pattern: {
        regexp: "^(.*):(\\d+):(\\d+): (erreur|avertissement)\\[(TOM-[A-Z]+-\\d+)\\]: (.*)$",
        file: 1,
        line: 2,
        column: 3,
        code: 5,
        message: 6,
    },
};

/** Type de tâche personnalisé « tomc » enregistré par l'extension. */
const TYPE_TACHE = "tomc";

interface ModeleTache {
    /** Nom affiché (ex. « build hello/main.tom (c11) »). */
    nom: string;
    args: string[];
    /** Groupe dans la liste des tâches. */
    groupe: "build" | "check" | "run" | "test";
}

/** Construit une tâche tomc pour un fichier donné. */
function construireTache(doc: vscode.Uri, modele: ModeleTache, portee: vscode.WorkspaceFolder | vscode.TaskScope): vscode.Task {
    const definition: vscode.TaskDefinition = { type: TYPE_TACHE, fichier: doc.fsPath };
    const execution = new vscode.ProcessExecution(config().get<string>("tomcPath", "tomc"), modele.args);
    const tache = new vscode.Task(definition, portee, modele.nom, "tomc", execution, [MATCHER_TOMC]);
    tache.group = vscode.TaskGroup.Build;
    tache.detail = modele.args.join(" ");
    return tache;
}

/** Modèles de tâches pour un fichier TOM (compilé avec le backend configuré). */
function modelesPour(doc: vscode.TextDocument): ModeleTache[] {
    const fichier = doc.uri.fsPath;
    const backend = config().get<string>("backend", "c11");
    const argsBuild = config().get<string[]>("buildArgs", []);
    const nomCourt = vscode.workspace.asRelativePath(fichier);
    return [
        {
            nom: `build ${nomCourt} (${backend})`,
            groupe: "build",
            args: ["build", fichier, "--backend", backend, ...argsBuild],
        },
        {
            nom: `check ${nomCourt}`,
            groupe: "check",
            args: ["check", fichier],
        },
        {
            nom: `run ${nomCourt} (${backend})`,
            groupe: "run",
            args: ["run", fichier, "--backend", backend, ...config().get<string[]>("runArgs", [])],
        },
        {
            nom: "test (tomc test)",
            groupe: "test",
            args: ["test"],
        },
    ];
}

class FournisseurTachesTom implements vscode.TaskProvider {
    provideTasks(): vscode.Task[] {
        const docs = vscode.workspace.textDocuments.filter((d) => d.languageId === "tom");
        const dossier = vscode.workspace.workspaceFolders?.[0];
        if (!dossier) return [];
        const taches: vscode.Task[] = [];
        for (const doc of docs) {
            for (const modele of modelesPour(doc)) {
                taches.push(construireTache(doc.uri, modele, dossier));
            }
        }
        return taches;
    }

    resolveTask(tache: vscode.Task): vscode.Task | undefined {
        // Résolution d'une tâche écrite à la main dans tasks.json : { "type": "tomc", "fichier": "…" }
        const fichier = tache.definition?.fichier as string | undefined;
        if (!fichier) return undefined;
        const args = (tache.definition?.args as string[] | undefined) ?? ["check", fichier];
        const portee = (tache.scope ?? vscode.TaskScope.Workspace) as vscode.WorkspaceFolder | vscode.TaskScope;
        return construireTache(vscode.Uri.file(fichier), { nom: tache.name ?? "tomc", args, groupe: "check" }, portee);
    }
}

/** Exécute la tâche tomc du groupe donné sur le document courant. */
async function executerTache(doc: vscode.TextDocument, groupe: "build" | "check" | "run" | "test"): Promise<void> {
    const modele = modelesPour(doc).find((m) => m.groupe === groupe);
    if (!modele) return;
    const dossier = vscode.workspace.getWorkspaceFolder(doc.uri) ?? vscode.workspace.workspaceFolders?.[0];
    const tache = construireTache(doc.uri, modele, dossier ?? vscode.TaskScope.Workspace);
    await vscode.tasks.executeTask(tache);
}

// --- Terminal intégré (exécution interactive) ---

let terminal: vscode.Terminal | undefined;

function terminalTom(): vscode.Terminal {
    terminal = terminal ?? vscode.window.createTerminal({ name: "TOM (tomc)" });
    terminal.show();
    return terminal;
}

// --- Commandes ---

async function commandeBuild(): Promise<void> {
    const doc = await documentTomActif();
    if (doc) await executerTache(doc, "build");
}

async function commandeCheck(): Promise<void> {
    const doc = await documentTomActif();
    if (doc) await executerTache(doc, "check");
}

async function commandeRun(): Promise<void> {
    const doc = await documentTomActif();
    if (!doc) return;
    const argsProgramme = await vscode.window.showInputBox({
        prompt: "Arguments passés au programme (après --) — laissez vide pour aucun",
        placeHolder: "ex. 10 20",
    });
    if (argsProgramme === undefined) return; // Échap : annulé.
    const tomc = config().get<string>("tomcPath", "tomc");
    const backend = config().get<string>("backend", "c11");
    const argsRun = config().get<string[]>("runArgs", []).map(citer).join(" ");
    const morceaux = [
        citer(tomc), "run", citer(doc.uri.fsPath), "--backend", backend,
        ...(argsRun.length > 0 ? [argsRun] : []),
    ];
    if (argsProgramme.trim().length > 0) morceaux.push("--", argsProgramme.trim());
    terminalTom().sendText(morceaux.join(" "), true);
}

async function commandeFormat(): Promise<void> {
    const doc = await documentTomActif();
    if (!doc) return;
    const tomc = config().get<string>("tomcPath", "tomc");
    await doc.save();
    await new Promise<void>((resoudre) => {
        execFile(tomc, ["fmt", doc.uri.fsPath], (erreur) => {
            if (erreur) {
                void vscode.window.showErrorMessage(`tomc fmt a échoué : ${String(erreur)}`);
            } else if (vscode.window.activeTextEditor?.document.uri.toString() === doc.uri.toString()) {
                // Recharger le document depuis le disque.
                void vscode.commands.executeCommand("workbench.action.files.revert");
            }
            resoudre();
        });
    });
}

async function commandeExplain(): Promise<void> {
    const code = await vscode.window.showInputBox({
        prompt: "Code du diagnostic à expliquer (ex. TOM-TYPE-007)",
        placeHolder: "TOM-XXX-NNN",
        validateInput: (s) => (/^TOM-[A-Z]+-\d+$/.test(s.trim()) ? undefined : "Format attendu : TOM-PHASE-NNN"),
    });
    if (!code) return;
    const tomc = config().get<string>("tomcPath", "tomc");
    const canal = vscode.window.createOutputChannel("TOM");
    canal.show();
    canal.appendLine(`$ ${tomc} explain ${code}`);
    execFile(tomc, ["explain", code.trim()], (erreur, stdout, stderr) => {
        if (stdout) canal.append(stdout);
        if (erreur) {
            canal.appendLine(String(stderr || erreur));
        }
    });
}

export function activate(context: vscode.ExtensionContext): void {
    // Serveur de langage.
    const scriptServeur = context.asAbsolutePath(path.join("out", "server.js"));
    const optionsServeur: ServerOptions = {
        run: { module: scriptServeur, transport: TransportKind.ipc },
        debug: { module: scriptServeur, transport: TransportKind.ipc, options: { execArgv: ["--nolazy", "--inspect=6009"] } },
    };
    const optionsClient: LanguageClientOptions = {
        documentSelector: [{ language: "tom" }],
        synchronize: { configurationSection: "tom" },
        outputChannelName: "TOM (serveur de langage)",
    };
    client = new LanguageClient("tomLangServer", "TOM", optionsServeur, optionsClient);
    void client.start();

    // Commandes.
    context.subscriptions.push(
        vscode.commands.registerCommand("tom.buildFile", commandeBuild),
        vscode.commands.registerCommand("tom.runFile", commandeRun),
        vscode.commands.registerCommand("tom.checkFile", commandeCheck),
        vscode.commands.registerCommand("tom.formatFile", commandeFormat),
        vscode.commands.registerCommand("tom.explainDiagnostic", commandeExplain),
        vscode.tasks.registerTaskProvider(TYPE_TACHE, new FournisseurTachesTom()),
    );
}

export function deactivate(): Thenable<void> | undefined {
    return client?.stop();
}
