"""Desktop control panel for the closed-cable AIS test fixture."""
from dataclasses import dataclass
from pathlib import Path
import json
import queue
import threading
import time
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

from ais_pluto import TARGETS, FREQ, MODES, waveform, write_iq, transmit, detect_pluto_usb, AUTO_URI

DEFAULT_URI = AUTO_URI
MODE_LABELS = {"ais":"AIS • пакеты", "cw":"Несущая", "tone":"FM • 2400 Гц", "preamble":"GMSK • преамбула"}
IF_LABELS = {100000:"+100 кГц",0:"0 кГц (прямой LO)"}

@dataclass(frozen=True)
class Settings:
    channel: int = 1
    mmsi: int | None = None
    interval: float = 200
    seconds: float = 20
    uri: str = DEFAULT_URI
    gain: float = -60
    shift: int = 0
    noise: float = 0
    bad_crc: bool = False
    mode: str = "ais"
    offset: int = 100000

    def validate(self, tx=False, confirmed=False):
        if self.mode not in MODES or self.offset not in IF_LABELS:
            raise ValueError("Выберите тип сигнала и цифровой IF.")
        if self.channel not in FREQ or (self.mmsi is not None and self.mmsi not in TARGETS):
            raise ValueError("Выберите канал и тестовые цели.")
        if not 50 <= self.interval <= 1000:
            raise ValueError("Интервал: от 50 до 1000 мс.")
        if not 0 < self.seconds <= 120:
            raise ValueError("Длительность: больше 0 и не более 120 с.")
        if not -89.75 <= self.gain <= -20:
            raise ValueError("Уровень TX: от −89.75 до −20 дБ.")
        if not -5000 <= self.shift <= 5000 or not 0 <= self.noise <= .03:
            raise ValueError("Сдвиг: ±5000 Гц; цифровой шум: 0…0.03.")
        if tx and (not confirmed or not self.uri.strip()):
            raise ValueError("Укажите URI Pluto и подтвердите закрытый кабельный стенд.")

    @property
    def count(self):
        return (len(TARGETS) if self.mmsi is None else 1) if self.mode=="ais" else 0

    @property
    def rate(self):
        # Match the hardware-rate generator's integer sample slots.
        return 60 * 2400000 / round(2400000 * self.interval / 1000) if self.mode=="ais" else 0


def run_job(settings, stop, events, *, tx=False, confirmed=False, path=None):
    """Worker; never accesses Tk. All messages are delivered on the UI thread."""
    try:
        settings.validate(tx, confirmed)
        events.put(("status", "Подготовка IQ…"))
        iq, meta = waveform(2400000, settings.interval, settings.channel,
                            mmsi=settings.mmsi, shift=settings.shift,
                            noise=settings.noise, bad_crc=settings.bad_crc,
                            mode=settings.mode, offset=settings.offset)
        if stop.is_set():
            events.put(("done", "Отменено до начала передачи."))
            return
        if path is not None:
            write_iq(path, iq)
            path.with_suffix(".json").write_text(json.dumps(meta, indent=2)+"\n", encoding="utf-8")
            events.put(("done", f"IQ и JSON сохранены: {path}"))
            return
        if not tx:
            raise ValueError("Не выбрано действие.")
        events.put(("status", "Подключение к Pluto / настройка TX…"))
        def active():
            events.put(("active", time.monotonic()))
        transmit(iq, meta, settings.uri, settings.gain, settings.seconds,
                 stop=stop, on_active=active,
                 on_configured=lambda detail: events.put(("status",detail)),
                 on_uri=lambda uri: events.put(("uri",uri)))
        events.put(("done", "Остановлено." if stop.is_set() else "Тест завершён."))
    except Exception as exc:
        events.put(("error", f"{type(exc).__name__}: {exc}"))


class Panel:
    def __init__(self, root):
        self.root = root
        root.title("AIS • ADALM-Pluto | TMR-880G")
        root.minsize(800, 690)
        self.events = queue.Queue()
        self.worker = None
        self.detecting = False
        self.usb_status = tk.StringVar(value="Поиск USB…")
        self.cancel = threading.Event()
        self.started = None
        self.closing = False
        self.duration = 0
        self.active_rate = 0
        self.fields = {}
        self.field_widgets = {}
        self.edit_menus = {}
        self.controls = []
        self.status = tk.StringVar(value="Готов к работе • TX не запущен")
        self.total = tk.StringVar(value="300")
        self.per_target = tk.StringVar(value="100")
        self.estimate = tk.StringVar(value="100")
        self.elapsed = tk.StringVar(value="0.0 с  |  ≈0 пакетов")
        self.confirm = tk.BooleanVar(value=False)
        self.bad_crc = tk.BooleanVar(value=False)

        style = ttk.Style(root)
        style.configure("Title.TLabel", font=("Segoe UI", 18, "bold"))
        style.configure("Metric.TLabel", font=("Segoe UI", 20, "bold"))
        style.configure("Treeview", rowheight=28)
        main = ttk.Frame(root, padding=12)
        main.pack(fill="both", expand=True)
        main.columnconfigure(0, weight=1)
        main.rowconfigure(5, weight=1)
        ttk.Label(main, text="Генератор AIS", style="Title.TLabel").grid(row=0, column=0, sticky="w")
        ttk.Label(main, text="Тест приёмника 880G · Невская губа · ADALM-Pluto").grid(row=1, column=0, sticky="w", pady=(0,8))

        top = ttk.Frame(main)
        top.grid(row=2, column=0, sticky="ew")
        top.columnconfigure(0, weight=1)
        top.columnconfigure(1, weight=1)
        radio = ttk.LabelFrame(top, text="Радиоканал и Pluto", padding=10)
        radio.grid(row=0, column=0, sticky="nsew", padx=(0,6))
        scenario = ttk.LabelFrame(top, text="Сценарий передачи", padding=10)
        scenario.grid(row=0, column=1, sticky="nsew", padx=(6,0))
        for frame in (radio, scenario):
            frame.columnconfigure(1, weight=1)
        self.field(radio, 0, "Канал", "channel", "AIS1 · 161.975 МГц", ("AIS1 · 161.975 МГц", "AIS2 · 162.025 МГц"))
        self.field(radio, 1, "URI Pluto", "uri", DEFAULT_URI)
        self.field(radio, 2, "Уровень TX, дБ", "gain", "-60")
        self.field(radio, 3, "Сдвиг, Гц", "shift", "0")
        self.field(radio, 4, "Цифровой IF", "offset", IF_LABELS[100000], tuple(IF_LABELS.values()))
        usb = ttk.Frame(radio)
        usb.grid(row=5,column=0,columnspan=2,sticky="ew",pady=(3,0))
        usb.columnconfigure(0,weight=1)
        ttk.Label(usb,textvariable=self.usb_status,wraplength=230).grid(row=0,column=0,sticky="w")
        self.detect_button=ttk.Button(usb,text="Авто USB",command=self.detect)
        self.detect_button.grid(row=0,column=1,sticky="e")
        self.controls.append(self.detect_button)

        self.field(scenario, 0, "Сигнал", "mode", MODE_LABELS["ais"], tuple(MODE_LABELS.values()))
        self.field(scenario, 1, "Цели", "mmsi", "Все 3", ("Все 3", "000000001", "000000002", "000000003"))
        self.field(scenario, 2, "Интервал, мс", "interval", "200", ("50", "100", "200", "500", "750", "1000"), editable=True)
        self.field(scenario, 3, "Длительность, с", "seconds", "20")
        self.field(scenario, 4, "Шум IQ (σ)", "noise", "0")
        bad = ttk.Checkbutton(scenario, text="Испорченный CRC", variable=self.bad_crc)
        bad.grid(row=5, column=0, columnspan=2, sticky="w")
        self.controls.append(bad)
        self.bad_control=bad

        metrics = ttk.Frame(main, padding=(0,8))
        metrics.grid(row=3, column=0, sticky="ew")
        for i,(label,var) in enumerate((("Пакетов/мин", self.total), ("На одну цель/мин", self.per_target), ("Пакетов за тест (≈)", self.estimate))):
            metrics.columnconfigure(i,weight=1)
            tile=ttk.Frame(metrics)
            tile.grid(row=0,column=i,sticky="w")
            ttk.Label(tile,textvariable=var,style="Metric.TLabel").pack(anchor="w")
            ttk.Label(tile,text=label).pack(anchor="w")

        targets = ttk.LabelFrame(main, text="Синтетические цели • фиксированные координаты", padding=8)
        targets.grid(row=4,column=0,sticky="ew")
        self.targets_frame=targets
        cols=("mmsi","lat","lon","sog","cog","rate")
        self.table=ttk.Treeview(targets,columns=cols,show="headings",height=3,selectmode="none")
        for key,label,width in zip(cols,("MMSI","Широта N","Долгота E","SOG, уз","COG, °","Пак./мин"),(110,110,110,75,75,90)):
            self.table.heading(key,text=label)
            self.table.column(key,width=width,minwidth=55,anchor="center")
        self.table.pack(fill="x")
        self.diag_note=ttk.Label(targets,wraplength=710,justify="left",padding=(8,12))
        self.table.tag_configure("off",foreground="#777777")

        logs=ttk.LabelFrame(main,text="Журнал",padding=8)
        logs.grid(row=5,column=0,sticky="nsew",pady=(6,6))
        logs.columnconfigure(0,weight=1)
        logs.rowconfigure(0,weight=1)
        self.log=tk.Text(logs,height=3,wrap="word",state="disabled",font=("Segoe UI",10))
        self.log.grid(row=0,column=0,sticky="nsew")
        scroll=ttk.Scrollbar(logs,command=self.log.yview)
        scroll.grid(row=0,column=1,sticky="ns")
        self.log.configure(yscrollcommand=scroll.set)

        bottom=ttk.Frame(main)
        bottom.grid(row=6,column=0,sticky="ew")
        bottom.columnconfigure(0,weight=1)
        confirm=ttk.Checkbutton(bottom,variable=self.confirm,
            text="Подтверждаю: экранированный кабель, аттенюаторы, без антенн, TX 880G заблокирован")
        confirm.grid(row=0,column=0,columnspan=3,sticky="w",pady=(0,8))
        self.controls.append(confirm)
        self.progress=ttk.Progressbar(bottom,mode="determinate",maximum=100)
        self.progress.grid(row=1,column=0,sticky="ew",padx=(0,10))
        ttk.Label(bottom,textvariable=self.elapsed).grid(row=1,column=1,columnspan=2,sticky="e")
        ttk.Label(bottom,textvariable=self.status,wraplength=740).grid(row=2,column=0,columnspan=3,sticky="w",pady=5)
        buttons=ttk.Frame(bottom)
        buttons.grid(row=3,column=0,columnspan=3,sticky="ew")
        self.export=ttk.Button(buttons,text="Сохранить IQ…",command=self.save)
        self.export.pack(side="left")
        self.stop_button=ttk.Button(buttons,text="Стоп",command=self.stop,state="disabled")
        self.stop_button.pack(side="right",padx=(8,0))
        self.start_button=ttk.Button(buttons,text="Запустить TX",command=self.start)
        self.start_button.pack(side="right")
        self.refresh()
        for var in self.fields.values():
            var.trace_add("write",self.refresh)
        self.confirm.trace_add("write",self.refresh)
        root.update_idletasks()
        root.minsize(max(800,root.winfo_reqwidth()),max(690,root.winfo_reqheight()))
        root.protocol("WM_DELETE_WINDOW",self.close)
        root.after(80,self.poll)
        self.detect()

    def detect(self):
        if self.detecting or self.worker is not None:return
        self.fields["uri"].set(AUTO_URI)
        self.detecting=True
        self.usb_status.set("Поиск USB…")
        self.detect_button.state(["disabled"])
        events=self.events
        def scan():
            try: events.put(("discovery",(True,detect_pluto_usb())))
            except Exception as exc: events.put(("discovery",(False,str(exc))))
        threading.Thread(target=scan,daemon=True).start()

    def field(self,parent,row,label,key,value,choices=None,editable=False):
        ttk.Label(parent,text=label).grid(row=row,column=0,sticky="w",padx=(0,10),pady=3)
        var=tk.StringVar(value=value)
        self.fields[key]=var
        widget=(ttk.Combobox(parent,textvariable=var,values=choices,state="normal" if editable else "readonly",width=21)
                if choices else ttk.Entry(parent,textvariable=var,width=23))
        widget.grid(row=row,column=1,sticky="ew",pady=3)
        self.controls.append(widget)
        self.field_widgets[key] = widget
        if not choices or editable:
            self.edit_menus[key] = self.enable_edit_menu(widget)

    @staticmethod
    def edit_action(widget, action):
        if widget.instate(["disabled"]):
            return "break"
        if action == "all":
            widget.selection_range(0, "end")
            widget.icursor("end")
        else:
            widget.event_generate(f"<<{action}>>")
        return "break"

    @classmethod
    def edit_shortcut(cls, widget, event):
        # Windows virtual-key codes identify the physical keys even under
        # the Cyrillic layout, where Tk's keysym is not a Latin letter.
        key = event.keysym.lower()
        if widget.tk.call("tk", "windowingsystem") == "win32":
            key = {65: "a", 67: "c", 86: "v", 88: "x"}.get(event.keycode, key)
        action = {"a": "all", "c": "Copy", "v": "Paste", "x": "Cut"}.get(key)
        if action:
            return cls.edit_action(widget, action)

    def enable_edit_menu(self, widget):
        menu = tk.Menu(widget, tearoff=False)
        for label, action in (("Вырезать", "Cut"), ("Копировать", "Copy"),
                              ("Вставить", "Paste"), ("Выделить всё", "all")):
            menu.add_command(label=label, command=lambda a=action: self.edit_action(widget, a))
        def show_menu(event):
            if not widget.instate(["disabled"]):
                widget.focus_set()
                try:
                    menu.tk_popup(event.x_root, event.y_root)
                finally:
                    menu.grab_release()
            return "break"
        widget.bind("<Button-3>", show_menu)
        widget.bind("<Control-KeyPress>", lambda event: self.edit_shortcut(widget, event))
        return menu

    def settings(self):
        v={key:var.get() for key,var in self.fields.items()}
        mode=next(k for k,label in MODE_LABELS.items() if label==v["mode"])
        offset=next(k for k,label in IF_LABELS.items() if label==v["offset"])
        return Settings(channel=1 if v["channel"].startswith("AIS1") else 2,
                        mmsi=None if v["mmsi"]=="Все 3" else int(v["mmsi"]),
                        interval=float(v["interval"]) if mode=="ais" else 200,seconds=float(v["seconds"]),
                        uri=v["uri"].strip(),gain=float(v["gain"]),shift=int(v["shift"]),
                        noise=float(v["noise"]) if mode=="ais" else 0,bad_crc=self.bad_crc.get() if mode=="ais" else False,
                        mode=mode,offset=offset)

    def refresh(self,*_):
        try:
            s=self.settings()
            s.validate()
            self.total.set(f"{s.rate:.1f}".removesuffix(".0") if s.count else "—")
            self.per_target.set(f"{s.rate/s.count:.1f}".removesuffix(".0") if s.count else "—")
            self.estimate.set(f"{s.rate*s.seconds/60:.0f}" if s.count else "—")
            self.targets_frame.configure(text="Синтетические цели • фиксированные координаты" if s.count else "Диагностический сигнал • пакетов нет")
            if s.count:
                self.diag_note.pack_forget()
                if not self.table.winfo_manager():self.table.pack(fill="x")
            else:
                self.table.pack_forget()
                center=FREQ[s.channel]-s.offset+round((s.offset+s.shift)/10)*10
                guide={"cw":"Ожидаем приём несущей и изменение RSSI, без преамбул.",
                       "tone":"Ожидаем слышимый тон 2400 Гц в голосовом профиле; в DISC возможны захваты P.",
                       "preamble":"Ожидаем рост счётчика P в DISC; CRC и цели не ожидаются."}[s.mode]
                self.diag_note.configure(text=f"Расчётный центр: {center/1e6:.6f} МГц; LO: {(FREQ[s.channel]-s.offset)/1e6:.6f} МГц.\n{guide}")
                if not self.diag_note.winfo_manager():self.diag_note.pack(fill="x")
            self.table.delete(*self.table.get_children())
            for ident,t in (TARGETS.items() if s.count else ()):
                selected=s.mmsi is None or s.mmsi==ident
                self.table.insert("", "end",values=(f"{ident:09d}",f'{t["lat"]:.4f}',f'{t["lon"]:.4f}',t["sog"],t["cog"],
                    f"{s.rate/s.count:.1f}" if selected else "—"),tags=() if selected else ("off",))
            valid=True
        except ValueError:
            self.total.set("—"); self.per_target.set("—"); self.estimate.set("—")
            self.table.delete(*self.table.get_children())
            valid=False
        if self.worker is None:
            diagnostic=self.fields["mode"].get()!=MODE_LABELS["ais"]
            for widget in (self.field_widgets["mmsi"],self.field_widgets["interval"],self.field_widgets["noise"],self.bad_control):
                widget.state(["disabled"] if diagnostic else ["!disabled"])
            self.export.configure(state="normal" if valid else "disabled")
            self.start_button.configure(state="normal" if valid and self.confirm.get() else "disabled")

    def append(self,message):
        self.log.configure(state="normal")
        self.log.insert("end",time.strftime("%H:%M:%S")+"  "+message+"\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def launch(self,tx=False,path=None):
        if self.worker is not None:return
        try:
            s=self.settings()
            s.validate(tx,self.confirm.get())
        except ValueError as exc:
            messagebox.showerror("Параметры",str(exc),parent=self.root)
            return
        self.cancel=threading.Event()
        self.started=None
        self.duration=s.seconds
        self.active_rate=s.rate
        self.progress["value"]=0
        self.elapsed.set("0.0 с  |  ≈0 пакетов" if s.count else "0.0 с")
        self.status.set("Подготовка IQ…")
        self.append(f"{'TX' if tx else 'Экспорт IQ'}: AIS{s.channel}, {MODE_LABELS[s.mode]}, IF {s.offset} Гц" + (f", {s.count} цели, {s.rate:.1f} пак./мин" if s.count else ""))
        for widget in self.controls:widget.state(["disabled"])
        for widget in (self.export,self.start_button):widget.state(["disabled"])
        self.stop_button.state(["!disabled"])
        self.worker=threading.Thread(target=run_job,args=(s,self.cancel,self.events),
                           kwargs=dict(tx=tx, confirmed=self.confirm.get(), path=path))
        self.worker.start()

    def start(self):
        self.launch(tx=True)

    def save(self):
        path=filedialog.asksaveasfilename(parent=self.root,title="Сохранить IQ и JSON",defaultextension=".cf32",
                                         filetypes=[("Complex float32 IQ","*.cf32")],initialfile="ais-test.cf32")
        if path:self.launch(path=Path(path))

    def stop(self):
        if self.worker is not None:
            self.cancel.set()
            self.status.set("Остановка… ожидание завершения операции Pluto")
            self.stop_button.state(["disabled"])

    def close(self):
        if self.worker is not None:
            self.closing=True
            self.stop()
        else:self.root.destroy()

    def poll(self):
        try:
            while True:
                kind,value=self.events.get_nowait()
                if kind=="active":
                    self.started=value
                    if not self.cancel.is_set():self.status.set("TX активен • закрытый стенд")
                    self.append("Pluto принял циклический IQ-буфер.")
                elif kind=="discovery":
                    self.detecting=False
                    ok,detail=value
                    self.usb_status.set(f"USB: {detail}" if ok else "USB: не обнаружен")
                    self.append(f"USB: {detail}")
                    if self.worker is None:self.detect_button.state(["!disabled"])
                elif kind=="uri":
                    self.usb_status.set(f"Подключение: {value}")
                    self.append(f"URI Pluto: {value}")
                elif kind=="status":
                    if not self.cancel.is_set():self.status.set(value)
                    self.append(value)
                elif kind in ("done","error"):
                    self.status.set(value if kind=="done" else "Ошибка • отключите RF при сомнении в состоянии Pluto")
                    self.append(value)
                    if self.worker:self.worker.join()
                    self.worker=None
                    if self.started is not None:
                        elapsed=min(self.duration,time.monotonic()-self.started)
                        if kind=="done" and not self.cancel.is_set():elapsed=self.duration
                        self.progress["value"]=100*elapsed/self.duration
                        self.elapsed.set(f"{elapsed:.1f} с" + (f"  |  ≈{elapsed*self.active_rate/60:.0f} пакетов" if self.active_rate else ""))
                    self.started=None
                    self.stop_button.state(["disabled"])
                    for widget in self.controls:widget.state(["!disabled"])
                    self.confirm.set(False)
                    self.refresh()
                    if kind=="error" and not self.closing:
                        messagebox.showerror("Ошибка",value,parent=self.root)
                    if self.closing:
                        self.root.destroy()
                        return
        except queue.Empty:pass
        if self.started is not None:
            elapsed=min(self.duration,time.monotonic()-self.started)
            self.progress["value"]=100*elapsed/self.duration
            self.elapsed.set(f"{elapsed:.1f} с" + (f"  |  ≈{elapsed*self.active_rate/60:.0f} пакетов" if self.active_rate else ""))
        self.root.after(80,self.poll)


if __name__=="__main__":
    root=tk.Tk()
    Panel(root)
    root.mainloop()
