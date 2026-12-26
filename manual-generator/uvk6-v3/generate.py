#!/usr/bin/env python3
"""Deterministic V3 manual preview; native shared-core LCD, no RF hardware."""
import argparse
import ctypes as C
import html
import pathlib
import subprocess
import tempfile
import json
import hashlib
import markdown
from overview import build_overview

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SOURCES = "triple controls plans ptt ptt_input scheduler detector environment window squelch display runtime probe tx_fsm storage telemetry loop".split()

def svg(data):
    assert len(data) == 1024
    pixels = "".join(f'<rect x="{x}" y="{y}" width="1" height="1"/>' for y in range(64) for x in range(128) if data[(y//8)*128+x] & (1<<(y%8)))
    return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 64" shape-rendering="crispEdges"><rect width="128" height="64" fill="#b5c99b"/><g fill="#17251a">'+pixels+'</g></svg>'

def render_text(text):
    return markdown.markdown(text, extensions=["tables", "fenced_code", "toc"])

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--output", type=pathlib.Path, default=HERE/"output")
    p.add_argument("--cc", default="cc")
    a=p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        lib=pathlib.Path(tmp)/"radio.so"
        subprocess.run([a.cc,"-std=c11","-shared","-fPIC","-O2","-I",str(ROOT),str(HERE/"bridge.c"),*[str(ROOT/"triple"/(s+".c")) for s in SOURCES],"-lm","-o",str(lib)],check=True)
        r=C.CDLL(str(lib))
        r.sim_frame.restype=C.POINTER(C.c_uint8)
        r.sim_tick.argtypes=[C.c_int,C.c_uint,C.c_int]
        def tick(key=16, ms=100, ptt=0):
            for _ in range(ms): r.sim_tick(key,ptt,0)
        def press(key,ms=100):
            tick(key,ms);tick()
        frames=[]
        def capture(name,title):
            data=bytes(r.sim_frame()[:1024])
            assert any(data), name
            path=a.output/(name+".svg")
            path.write_text(svg(data),encoding="utf-8")
            frames.append((name,title,data))
        build_overview(r,a.output)
        r.manual_init();tick(ms=1000);capture("home","Основной экран")
        press(11);capture("select","Выбор следующей ВРС")
        press(12,750);capture("menu","Главное меню: длительное M")
        assert r.manual_menu()==9
        for name,title,expected in [("power","POWER",7),("sql","SQL",1),("mic","MIC",12),("display","DISP",13),("led","LED",11),("eng","ENG",14)]:
            press(11)
            assert r.manual_menu()==expected, name
            capture(name,title)
        press(12)
        for i,(name,title,expected) in enumerate([("type","TYPE",2),("step","STEP",3),("auto","AUTO",4),("syl","SYL",5),("tot","TOT",6),("cal","CAL",8)]):
            if i: press(11)
            assert r.manual_menu()==expected, name
            capture(name,title)
            if expected in (4,5,8):
                press(12)
                for j in range(1,21 if expected==8 else 6):
                    assert r.manual_submenu()==j, (name,j)
                    capture(f"{name}-{j:02}",f"{title}: пункт {j}")
                    if j<(20 if expected==8 else 5): press(11)
                press(13)
        press(13);assert r.manual_menu()==14
        press(11);assert r.manual_menu()==10
        capture("tm","TM — телеметрия")
        press(12);capture("tm-mode","TM MODE")
        press(11);capture("tm-uart","TM UART")
        r.manual_init();tick(ms=1000)
        press(14);capture("off","Отключение контроля выбранной ВРС")
        press(14,750);capture("all-on","Включение всех ВРС")
        press(15,750);capture("locked","Блокировка клавиатуры")
        press(15,750);press(12);capture("station","Управление выбранной ВРС")
        press(13);press(5,750);capture("frequency","Прямой ввод частоты")
        for k in (1,5,6,8,0,0): press(k)
        capture("frequency-digits","Ввод 156800")
        press(12);capture("frequency-confirm","Подтверждение частоты")
        r.manual_init();tick(ms=1000)
        press(12,750);press(12);press(12)
        assert r.manual_editor()==1
        for i,name in enumerate(("NAME","RX","TX","MOD","RCODE","TCODE","ROGER","SAVE")):
            assert r.manual_item()==i
            capture("editor-"+name.lower(), "Редактор: "+name)
            press(12)
            capture("edit-"+name.lower(), "Редактирование: "+name)
            if i==7:
                press(12);assert r.manual_users()==1
            else:
                press(13);press(11)
        capture("saved","Канал сохранён в оперативной памяти модели")
        r.manual_init();tick(ms=1000)
        r.manual_fixture()
        tick(ms=1000)
        r.sim_signal(1,60);tick(ms=500)
        assert r.manual_rx()==1
        capture("rx-b","Приём на ВРС B")
        r.sim_signal(1,0);tick(ms=600)
        assert r.manual_rx()==-1
        capture("rx-age-seconds","Давность приёма: секунды")
        tick(ms=61000);capture("rx-age-minutes","Давность приёма: минуты")
        for i in range(3):
            tick(ms=150,ptt=1<<i)
            assert r.sim_tx(), i
            capture("tx-"+str(i),"Виртуальная передача "+ "ABC"[i])
            tick(ms=500)
            assert not r.sim_tx()
        assert frames[0][2]!=frames[1][2], "Selection did not change LCD"
        assert frames[1][2]!=frames[2][2], "Menu did not open"
    sha=subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip()
    dirty=bool(subprocess.check_output(["git","status","--porcelain","--untracked-files=no"],cwd=ROOT,text=True).strip())
    (a.output/"capture-source.json").write_text(json.dumps({"sha":sha,"dirty":dirty},indent=2),encoding="utf-8")
    intro=(HERE/"chapters/01-introduction.md").read_text(encoding="utf-8")
    manual=(ROOT/"platforms/uvk6-v3/USER-MANUAL-RU.md").read_text(encoding="utf-8")
    (a.output/"frames.json").write_text(json.dumps([{"id":n,"caption":t,"sha256":hashlib.sha256(d).hexdigest()} for n,t,d in frames],ensure_ascii=False,indent=2),encoding="utf-8")
    overview=(HERE/"chapters/02-display.md").read_text(encoding="utf-8")
    figures="".join(f'<figure><img src="{name}.svg" alt="{html.escape(title)}"><figcaption>{html.escape(title)}</figcaption></figure>' for name,title,_ in frames)
    page='<!doctype html><html lang="ru"><meta charset="utf-8"><title>TMRadio V3 1.089</title><style>body{font:16px system-ui;max-width:900px;margin:40px auto;padding:20px}table{border-collapse:collapse;width:100%}td,th{border:1px solid #bbb;padding:6px;text-align:left}h2{border-bottom:1px solid #bbb}pre{white-space:pre-wrap}figure{break-inside:avoid}img{width:384px;max-width:100%;image-rendering:pixelated}@media print{body{margin:0}}</style><h1>TMRadio V3 — 1.089</h1><p>Исходники: '+sha+(' (изменённое рабочее дерево)' if dirty else '')+'</p><p>Предварительное руководство. Кадры общего ядра в программной модели; не аппаратные снимки V3.</p>'+render_text(intro)+render_text(overview)+figures+render_text(manual)+'</html>'
    (a.output/"index.html").write_text(page,encoding="utf-8")
    print(a.output/"index.html")

if __name__=="__main__":
    main()
