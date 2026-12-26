#!/usr/bin/env python3
"""Assemble the V3 manual from existing SVG captures; no emulator compilation."""
import argparse
import base64
import html
import json
import pathlib
import re
import subprocess
import markdown
from menu_tree import build_trees

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--frames", type=pathlib.Path, required=True)
    p.add_argument("--output", type=pathlib.Path, required=True)
    p.add_argument("--pdf", action="store_true")
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    build_trees(a.output)
    manifest = json.loads((a.frames/"frames.json").read_text(encoding="utf-8"))
    frames = {x["id"]: x for x in manifest}
    if len(frames) != len(manifest):
        raise ValueError("Duplicate frame IDs")
    used = set()
    def figure(name):
        if name not in frames:
            raise ValueError("Missing frame: "+name)
        used.add(name)
        return '\n\n![%s](%s.svg)\n\n' % (frames[name]["caption"],name)
    intro = (HERE/"chapters/01-introduction.md").read_text(encoding="utf-8")
    overview = (HERE/"chapters/02-display.md").read_text(encoding="utf-8")
    manual = (ROOT/"platforms/uvk6-v3/USER-MANUAL-RU.md").read_text(encoding="utf-8")
    manual = re.sub(r"^# .*?\n","",manual,count=1)
    manual = re.sub(r"## Назначение и ограничения\n.*?(?=\n## )","",manual,flags=re.S)
    groups = {
        "Экран и клавиатура": ["station","off","all-on","locked","frequency","frequency-digits","frequency-confirm","rx-b","rx-age-seconds","rx-age-minutes","tx-0","tx-1","tx-2"],
        "Главное меню": ["menu","power","sql","mic","display","led","eng"],
        "Инженерное меню": ["type","step","auto","syl","tot","cal"]+[f"{n}-{i:02}" for n,k in (("auto",5),("syl",5),("cal",20)) for i in range(1,k+1)],
        "Память каналов": [x for n in ("name","rx","tx","mod","rcode","tcode","roger","save") for x in ("editor-"+n,"edit-"+n)]+["saved"],
        "Особенности V3": ["tm","tm-mode","tm-uart"],
    }
    parts = re.split(r"(?=^## )",manual,flags=re.M)
    for i,part in enumerate(parts):
        title=part.splitlines()[0].removeprefix("## ") if part.strip() else ""
        if title in groups:
            parts[i] += "\n### Иллюстрации к разделу\n"+ "".join(figure(n) for n in groups[title])
    extra = [n for n in frames if n not in used and n not in ("home","select")]
    body = intro+"\n\n"+overview+"\n\n"+"\n".join(parts)
    if extra:
        body += "\n## Дополнительные кадры\n"+"".join(figure(n) for n in extra)
    md=markdown.Markdown(extensions=["tables","fenced_code","toc"])
    rendered=md.convert(body)
    def embed(m):
        name=m.group(1)
        if not re.fullmatch(r"[a-z0-9-]+\.svg",name):
            raise ValueError("Unexpected image path: "+name)
        data=((a.output if name in ('menu-tree.svg','menu-eng.svg') else a.frames)/name).read_bytes()
        if b"<svg" not in data:
            raise ValueError("Invalid SVG: "+name)
        return 'src="data:image/svg+xml;base64,'+base64.b64encode(data).decode("ascii")+'"'
    rendered=re.sub(r'src="([^"]+)"',embed,rendered)
    rendered=re.sub(r'<p>(<img [^>]+?alt="([^"]*)"[^>]*>)</p>',r'<figure>\1<figcaption>\2</figcaption></figure>',rendered)
    sha=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    provenance=a.frames/"capture-source.json"
    capture=json.loads(provenance.read_text(encoding="utf-8")) if provenance.exists() else {}
    css="""@page{size:A4;margin:18mm;@bottom-center{content:counter(page)}}body{font:11pt 'DejaVu Sans',sans-serif;color:#202820;max-width:900px;margin:2em auto;padding:0 1em}h1,h2,h3{break-after:avoid;color:#23483d}h2{border-bottom:1px solid #a5b5ad}table{border-collapse:collapse;width:100%;font-size:10pt}td,th{border:1px solid #a5b5ad;padding:6px;vertical-align:top}th{background:#e8efeb}figure{break-inside:avoid;text-align:center;margin:1em 0}img{width:95%;max-width:520px;image-rendering:pixelated}figcaption{font-size:9pt;color:#405047}pre{white-space:pre-wrap}a{color:#23483d}nav{break-after:page}tr{break-inside:avoid}"""
    page='<!doctype html><html lang="ru"><head><meta charset="utf-8"><title>Triple Marine Radio V3 1.089</title><style>'+css+'</style></head><body><header><h1>Triple Marine Radio 1.089</h1><p>Quansheng UV-K6 V3 — руководство пользователя</p><p>Редакция документа: '+html.escape(sha)+'<br>Источник кадров: '+html.escape(str(capture.get("sha","не указан в архиве")))+'</p><p>Иллюстрации интерфейса UV-K6 V3.</p></header><nav><h2>Содержание</h2>'+md.toc+'</nav>'+rendered+'</body></html>'
    target=a.output/"TMRadio-V3-1.089-RU.html"
    target.write_text(page,encoding="utf-8")
    if a.pdf:
        from weasyprint import HTML
        HTML(filename=str(target)).write_pdf(str(target.with_suffix(".pdf")))
    print(target)

if __name__=="__main__":
    main()
