#!/usr/bin/env python3
"""Génère les PDF de référence TOM depuis docs/pdf_src/*.md.

Usage : python3 scripts/build_pdfs.py <tomc> [dossier de sortie]

Garanties :
  - chaque bloc ```tom est un programme complet vérifié par « tomc check »
    (code 0) ; chaque bloc ```tom-rejet CODE doit être refusé avec CODE ;
    ```tom-fragment n'est pas vérifié et est présenté comme un extrait ;
  - les tableaux {{GRAMMAR}}, {{KEYWORDS}}, {{PRECEDENCE}}, {{DIAGNOSTICS}},
    {{OPEN}} et {{RATIFIED}} sont lus dans spec/ au moment de la génération.
La génération échoue si un exemple ne se comporte pas comme annoncé.
Sous-ensemble Markdown : # ## ###, paragraphes, listes « - » et « 1. »,
tableaux « | », blocs de code, **gras**, `code`.
"""
import html
import os
import re
import subprocess
import sys
import tempfile
import tomllib

from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import mm
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (KeepTogether, PageBreak, Paragraph, Preformatted, SimpleDocTemplate,
                                Spacer, Table, TableStyle)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT_DIR = "/usr/share/fonts/truetype/dejavu"
pdfmetrics.registerFont(TTFont("Sans", os.path.join(FONT_DIR, "DejaVuSans.ttf")))
pdfmetrics.registerFont(TTFont("Sans-Bold", os.path.join(FONT_DIR, "DejaVuSans-Bold.ttf")))
pdfmetrics.registerFont(TTFont("Sans-Oblique", os.path.join(FONT_DIR, "DejaVuSans-Oblique.ttf")))
pdfmetrics.registerFont(TTFont("Mono", os.path.join(FONT_DIR, "DejaVuSansMono.ttf")))
pdfmetrics.registerFontFamily("Sans", normal="Sans", bold="Sans-Bold", italic="Sans-Oblique",
                              boldItalic="Sans-Bold")

FRAME_W = A4[0] - 40 * mm - 12  # largeur utile du cadre (marges 20 mm, rembourrage 6 pt)
INK = colors.HexColor("#1f2933")
ACCENT = colors.HexColor("#1d4e89")
MUTED = colors.HexColor("#5f6b7a")
RULE = colors.HexColor("#c9d2dc")
CODE_BG = colors.HexColor("#f3f5f8")
HEAD_BG = colors.HexColor("#e6edf5")

S = {
    "title": ParagraphStyle("title", fontName="Sans-Bold", fontSize=24, leading=30, textColor=ACCENT,
                            spaceAfter=10),
    "subtitle": ParagraphStyle("subtitle", fontName="Sans", fontSize=12.5, leading=17, textColor=INK,
                               spaceAfter=18),
    "meta": ParagraphStyle("meta", fontName="Sans", fontSize=9.5, leading=13, textColor=MUTED),
    "h1": ParagraphStyle("h1", keepWithNext=1, fontName="Sans-Bold", fontSize=15, leading=19, textColor=ACCENT,
                         spaceBefore=14, spaceAfter=6),
    "h2": ParagraphStyle("h2", keepWithNext=1, fontName="Sans-Bold", fontSize=12, leading=15, textColor=INK,
                         spaceBefore=10, spaceAfter=4),
    "h3": ParagraphStyle("h3", keepWithNext=1, fontName="Sans-Bold", fontSize=10.5, leading=13, textColor=INK,
                         spaceBefore=8, spaceAfter=3),
    "body": ParagraphStyle("body", fontName="Sans", fontSize=10, leading=14.2, textColor=INK,
                           spaceAfter=6),
    "bullet": ParagraphStyle("bullet", fontName="Sans", fontSize=10, leading=14, textColor=INK,
                             leftIndent=14, bulletIndent=3, spaceAfter=2.5),
    "cell": ParagraphStyle("cell", fontName="Sans", fontSize=8.6, leading=11, textColor=INK),
    "cellh": ParagraphStyle("cellh", fontName="Sans-Bold", fontSize=8.6, leading=11, textColor=INK),
    "code": ParagraphStyle("code", fontName="Mono", fontSize=8.3, leading=10.6, textColor=INK),
    "caption": ParagraphStyle("caption", fontName="Sans-Oblique", fontSize=8.3, leading=10.5,
                              textColor=MUTED, spaceAfter=8),
    "status": ParagraphStyle("status", fontName="Sans", fontSize=9.5, leading=13.5, textColor=INK),
}


def inline(text):
    """Échappe le XML puis traduit **gras** et `code`."""
    parts = re.split(r"(`[^`]+`)", text)
    out = []
    for p in parts:
        if p.startswith("`") and p.endswith("`") and len(p) > 1:
            out.append('<font name="Mono" size="8.8">' + html.escape(p[1:-1], quote=False) + "</font>")
        else:
            e = html.escape(p, quote=False)
            e = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", e)
            out.append(e)
    return "".join(out)

# ------------------------------------------------------------- tableaux tirés de spec/


def md_table(rows):
    return "\n".join("| " + " | ".join(c.replace("|", "\\|") for c in r) + " |" for r in rows)


def gen_grammar():
    with open(os.path.join(ROOT, "spec", "grammar.ebnf"), encoding="utf-8") as f:
        return "```ebnf\n" + f.read().rstrip() + "\n```"


def gen_keywords():
    act, res = [], []
    with open(os.path.join(ROOT, "spec", "keywords.txt"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or not line.strip():
                continue
            w, st = line.split()
            (act if st == "active" else res).append(f"`{w}`")
    return md_table([["Statut", "Mots"], ["Actifs (16)", " ".join(act)],
                     [f"Réservés pour une version future ({len(res)})", " ".join(res)]])


def gen_precedence():
    with open(os.path.join(ROOT, "spec", "operators.toml"), "rb") as f:
        ops = tomllib.load(f)
    rows = [["Niveau", "Opérateurs", "Associativité"]]
    assoc = {"left": "gauche", "right": "droite", "non_associative": "non associatif"}
    for lvl in sorted(ops["precedence"], key=lambda x: -x["level"]):
        rows.append([str(lvl["level"]), " ".join(f"`{o}`" for o in lvl["operators"]), assoc[lvl["associativity"]]])
    return md_table(rows)


def gen_diagnostics():
    with open(os.path.join(ROOT, "spec", "diagnostics.toml"), "rb") as f:
        d = tomllib.load(f)
    sev = {"error": "erreur", "warning": "avertissement"}
    rows = [["Code", "Sévérité", "Description", "Statut"]]
    for x in d["diagnostic"]:
        st = {"registered": "enregistré", "proposed": "proposé", "initial-registry": "enregistré"}.get(
            x.get("status", ""), x.get("status", ""))
        desc = x["summary"] + (f" (alias {', '.join(x['aliases'])})" if x.get("aliases") else "")
        rows.append([f"`{x['code']}`", sev[x["severity"]], desc, st])
    return md_table(rows)


def od_rows(ratified):
    with open(os.path.join(ROOT, "spec", "OPEN_DECISIONS.md"), encoding="utf-8") as f:
        text = f.read()
    rows = [["ID", "Sujet", "État"]]
    for line in text.splitlines():
        m = re.match(r"\| (OD-\d+) \| ([^|]+)\|(.*)\|\s*$", line)
        if not m:
            continue
        cells = [c.strip() for c in line.strip("|").split("|")]
        partial = "RATIFIÉ" in line and ("OUVERT" in line)
        if ratified and "RATIFIÉ" in line:
            state = "ratifié en partie" if partial else "ratifié"
            rows.append([cells[0], cells[1], state])
        elif not ratified and ("RATIFIÉ" not in line or partial):
            state = "ouvert en partie" if partial else "ouvert"
            rows.append([cells[0], cells[1], state])
    return md_table(rows)


PLACEHOLDERS = {
    "{{GRAMMAR}}": gen_grammar, "{{KEYWORDS}}": gen_keywords, "{{PRECEDENCE}}": gen_precedence,
    "{{DIAGNOSTICS}}": gen_diagnostics, "{{OPEN}}": lambda: od_rows(False),
    "{{RATIFIED}}": lambda: od_rows(True),
}

# ------------------------------------------------------------- vérification des exemples


def verify(tomc, lang, code, where):
    if lang == "tom-fragment" or not lang.startswith("tom"):
        return
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "exemple.tom")
        with open(path, "w", encoding="utf-8") as f:
            f.write(code + "\n")
        r = subprocess.run([tomc, "check", path], capture_output=True, text=True)
        if lang == "tom":
            if r.returncode != 0:
                raise SystemExit(f"{where} : l'exemple devrait compiler :\n{code}\n{r.stderr}")
        else:
            want = lang.split()[1]
            if r.returncode != 1 or want not in r.stderr:
                raise SystemExit(f"{where} : l'exemple devrait être refusé par {want} :\n{code}\n{r.stderr}")


# ------------------------------------------------------------- rendu


def table_flowable(lines):
    rows = []
    for ln in lines:
        cells = [c.strip().replace("\\|", "|") for c in re.split(r"(?<!\\)\|", ln.strip().strip("|"))]
        if all(re.fullmatch(r":?-{2,}:?", c) for c in cells if c):
            continue
        rows.append(cells)
    ncol = max(len(r) for r in rows)
    rows = [r + [""] * (ncol - len(r)) for r in rows]
    width = FRAME_W
    lens = [max(min(len(r[i]), 60) for r in rows) + 4 for i in range(ncol)]
    # Une colonne n'est jamais plus étroite que son mot le plus long.
    longest = [max((len(w.strip("`*")) for r in rows for w in r[i].split()), default=1) for i in range(ncol)]
    tot = sum(lens)
    floor = [lw * 5.4 + 10 for lw in longest]
    widths = [max(width * l / tot, 18 * mm, f) for l, f in zip(lens, floor)]
    extra = sum(widths) - width
    if extra > 0:  # reprendre l'excédent sur les colonnes qui ont de la marge
        slack = [max(w - f, 0) for w, f in zip(widths, floor)]
        total_slack = sum(slack) or 1
        widths = [w - extra * s / total_slack for w, s in zip(widths, slack)]
    data = [[Paragraph(inline(c), S["cellh"] if i == 0 else S["cell"]) for c in r] for i, r in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), HEAD_BG),
        ("GRID", (0, 0), (-1, -1), 0.4, RULE),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LEFTPADDING", (0, 0), (-1, -1), 4), ("RIGHTPADDING", (0, 0), (-1, -1), 4),
        ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 3),
    ]))
    return [t, Spacer(1, 8)]


def code_flowable(lang, code):
    """Bloc de code ; découpé par tranches de 50 lignes pour tenir sur une page."""
    lines = code.split("\n")
    out = []
    for k in range(0, len(lines), 50):
        pre = Preformatted("\n".join(lines[k:k + 50]), S["code"])
        t = Table([[pre]], colWidths=[FRAME_W])
        t.setStyle(TableStyle([
            ("BACKGROUND", (0, 0), (-1, -1), CODE_BG), ("BOX", (0, 0), (-1, -1), 0.4, RULE),
            ("LEFTPADDING", (0, 0), (-1, -1), 7), ("TOPPADDING", (0, 0), (-1, -1), 5),
            ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ]))
        out.append(t)
    if lang == "tom":
        out.append(Paragraph("Programme complet, vérifié par tomc check lors de la génération de ce document.", S["caption"]))
    elif lang.startswith("tom-rejet"):
        out.append(Paragraph(f"Programme refusé par tomc avec {lang.split()[1]} (vérifié lors de la génération).", S["caption"]))
    elif lang == "tom-fragment":
        out.append(Paragraph("Extrait : ne constitue pas un programme complet.", S["caption"]))
    else:
        out.append(Spacer(1, 6))
    return out


def parse(md, tomc, name):
    for k, fn in PLACEHOLDERS.items():
        if k in md:
            md = md.replace(k, fn())
    lines = md.split("\n")
    meta = {}
    while lines and re.match(r"^[a-z_]+: ", lines[0]):
        k, v = lines.pop(0).split(": ", 1)
        meta[k] = v
    story = []
    i = 0
    para = []

    def flush():
        if para:
            story.append(Paragraph(inline(" ".join(para)), S["body"]))
            para.clear()

    while i < len(lines):
        ln = lines[i]
        if ln.startswith("```"):
            flush()
            lang = ln[3:].strip()
            j = i + 1
            buf = []
            while not lines[j].startswith("```"):
                buf.append(lines[j])
                j += 1
            code = "\n".join(buf)
            for k, cl in enumerate(buf):
                if len(cl) > 90:
                    raise SystemExit(f"{name}:{i + 2 + k} : ligne de code de {len(cl)} caractères (90 au plus)")
            verify(tomc, lang, code, f"{name}:{i + 1}")
            fl = code_flowable(lang, code)
            story.extend([KeepTogether(fl)] if len(buf) < 40 else fl)
            i = j + 1
            continue
        if ln.startswith("|"):
            flush()
            j = i
            while j < len(lines) and lines[j].startswith("|"):
                j += 1
            tf = table_flowable(lines[i:j])
            story.extend([KeepTogether(tf)] if j - i <= 16 else tf)
            i = j
            continue
        m = re.match(r"^(#{1,3}) (.*)", ln)
        if m:
            flush()
            lvl = len(m.group(1))
            if lvl == 1 and story:
                story.append(Spacer(1, 4))
            story.append(Paragraph(inline(m.group(2)), S[f"h{lvl}"]))
            i += 1
            continue
        m = re.match(r"^(- |\d+\. )(.*)", ln)
        if m:
            flush()
            text = m.group(2)
            j = i + 1
            while j < len(lines) and lines[j].startswith("  ") and lines[j].strip():
                text += " " + lines[j].strip()
                j += 1
            bullet = "•" if m.group(1) == "- " else m.group(1).strip()
            story.append(Paragraph(inline(text), S["bullet"], bulletText=bullet))
            i = j
            continue
        if ln.strip() == "---":
            flush()
            story.append(PageBreak())
            i += 1
            continue
        if not ln.strip():
            flush()
        else:
            para.append(ln.strip())
        i += 1
    flush()
    # Un titre reste sur la même page que l'élément qui le suit.
    grouped = []
    k = 0
    while k < len(story):
        f = story[k]
        if isinstance(f, Paragraph) and f.style.name in ("h1", "h2", "h3") and k + 1 < len(story):
            chain = [f]
            k += 1
            while k < len(story) and isinstance(story[k], Paragraph) and story[k].style.name in ("h1", "h2", "h3"):
                chain.append(story[k])
                k += 1
            if k < len(story):
                chain.append(story[k])
                k += 1
            grouped.append(KeepTogether(chain))
        else:
            grouped.append(f)
            k += 1
    return meta, grouped


def build(src, out_dir, tomc):
    name = os.path.splitext(os.path.basename(src))[0]
    with open(src, encoding="utf-8") as f:
        meta, story = parse(f.read(), tomc, name)
    title = meta.get("title", name)
    cover = [Spacer(1, 40 * mm), Paragraph("TOM", ParagraphStyle("brand", fontName="Sans-Bold", fontSize=13,
                                                                  textColor=MUTED, spaceAfter=8)),
             Paragraph(inline(title), S["title"]), Paragraph(inline(meta.get("subtitle", "")), S["subtitle"])]
    box = Table([[Paragraph(inline(meta.get("status", "")), S["status"])]], colWidths=[FRAME_W])
    box.setStyle(TableStyle([("BOX", (0, 0), (-1, -1), 0.8, ACCENT), ("BACKGROUND", (0, 0), (-1, -1), HEAD_BG),
                             ("LEFTPADDING", (0, 0), (-1, -1), 9), ("TOPPADDING", (0, 0), (-1, -1), 8),
                             ("BOTTOMPADDING", (0, 0), (-1, -1), 8)]))
    cover += [box, Spacer(1, 10 * mm),
              Paragraph("Langage TOM, sous-ensemble 0.1 · compilateur tomc 0.1.0 (bootstrap C11) · révision du 9 décembre 2026", S["meta"]),
              Paragraph("Exemples vérifiés par tomc ; tableaux extraits de spec/ lors de la génération.", S["meta"]),
              PageBreak()]

    def decorate(canvas, doc):
        canvas.saveState()
        canvas.setFont("Sans", 7.8)
        canvas.setFillColor(MUTED)
        if doc.page > 1:
            canvas.drawString(20 * mm, A4[1] - 12 * mm, f"TOM — {meta.get('short', title)}")
            canvas.drawRightString(A4[0] - 20 * mm, A4[1] - 12 * mm, "sous-ensemble 0.1 · décembre 2026")
            canvas.setStrokeColor(RULE)
            canvas.line(20 * mm, A4[1] - 13.5 * mm, A4[0] - 20 * mm, A4[1] - 13.5 * mm)
            canvas.drawCentredString(A4[0] / 2, 10 * mm, f"{doc.page}")
        canvas.restoreState()

    out = os.path.join(out_dir, name + ".pdf")
    doc = SimpleDocTemplate(out, pagesize=A4, leftMargin=20 * mm, rightMargin=20 * mm, topMargin=20 * mm,
                            bottomMargin=18 * mm, title=f"TOM — {title}", author="Projet TOM",
                            subject="Spécification et documentation du langage TOM, sous-ensemble 0.1")
    doc.build(cover + story, onFirstPage=decorate, onLaterPages=decorate)
    return out


def main():
    tomc = os.path.abspath(sys.argv[1])
    out_dir = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "docs", "pdf")
    os.makedirs(out_dir, exist_ok=True)
    src_dir = os.path.join(ROOT, "docs", "pdf_src")
    for f in sorted(os.listdir(src_dir)):
        if f.endswith(".md"):
            print("généré :", build(os.path.join(src_dir, f), out_dir, tomc))


if __name__ == "__main__":
    main()
