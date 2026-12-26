"""RT-880G telemetry reader 1.1. W83 and AIRREC2/3. No commands sent to radio."""
import binascii
import json
import queue
import struct
import threading
import time
from collections import deque
from datetime import datetime
from pathlib import Path
import sys
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

HERE = Path(__file__).resolve().parent
if not (HERE / 'w83_collect.py').exists():
    sys.path.insert(0, str(HERE.parents[1] / 'tools'))
from w83_collect import decode
from air_record_read import frames, metadata

class Windows:
    def __init__(self):
        self.buf = bytearray()
        self.pending = self.prev = None
        self.crc = self.gaps = self.drops = self.broken = 0

    def feed(self, chunk):
        b = self.buf
        b.extend(chunk)
        while True:
            i = b.find(b'\x57\x83')
            if i < 0:
                del b[:-1]
                return
            del b[:i]
            if len(b) < 8:
                return
            kind, n, seq, drops = struct.unpack_from('<BBHH', b, 2)
            if ((kind == 1 and n != 18) or (kind == 2 and not 8 <= n <= 96)
                    or (kind == 3 and n not in (5,29)) or (kind == 4 and n != 6)
                    or (kind == 5 and n != 24)):
                del b[0]
                self.broken += 1
                continue
            if len(b) < n+10:
                return
            packet = b[:n+10]
            if binascii.crc_hqx(packet[:-2], 65535) != int.from_bytes(packet[-2:], 'little'):
                self.crc += 1
                del b[0]
                continue
            del b[:n+10]
            if self.prev is not None and seq != (self.prev+1) % 65536:
                self.gaps += 1
                if self.pending is not None:
                    self.pending['partial'] = True
            self.prev, self.drops = seq, drops
            if kind == 5:
                vals = struct.unpack_from('<III4H4B', packet, 8)
                r = dict(zip('us duration_us samples sync bad ok rescued channel gain_db sql flags'.split(), vals))
                if r['channel'] > 1:
                    self.broken += 1
                    continue
                r.update(source='AIS', seq=seq, drops=drops, hz=(161975000,162025000)[r['channel']])
                yield r
                continue
            r = next(decode(packet), None)
            if r is None:
                self.broken += 1
                continue
            if kind == 1:
                if self.pending is not None:
                    self.broken += 1
                self.pending = dict(r, source='TMR', samples=[], partial=False)
            elif kind == 2 and self.pending is not None:
                samples = self.pending['samples']
                if len(samples)+len(r['samples']) <= 512:
                    samples.extend(r['samples'])
                else:
                    self.pending['partial'] = True
            elif kind == 3:
                w, self.pending = self.pending, None
                if w is None:
                    self.broken += 1
                    continue
                w.update(end=r, duration_us=(r['us']-w['us']) % 2**32)
                yield w
            elif kind == 4:
                yield dict(r, source='EVENT')

def describe(w):
    src = w['source']
    if src == 'TMR':
        s = w['samples']
        good = [i['rssi'] for i in s if i['flags'] & 1]
        rssi = f'{min(good)}…{max(good)}' if good else '—'
        end = w['end']
        verdict = 'неполное' if w['partial'] else 'прервано' if end['reason'] else (
            'проход' if end.get('flags',0)&1 else 'закрыто')
        label = f"TMR {w['slot']+1}"
        detail = f"RSSI {rssi}   SQL {w['sql']}   {verdict}"
        count = len(s)
    elif src == 'AIS':
        label = 'AIS '+('A','B')[w['channel']]
        count = w['samples']
        detail = f"Синхр. {w['sync']}   Ошибки {w['bad']}   OK {w['ok']+w['rescued']}   +{w['gain_db']} dB"
        if w['flags'] & 14:
            detail += '   !'
    else:
        return (w['seq'], 'AIR REC', f"{w['frequency_hz']/1e6:.5f}", f"{w['duration_ms']:.2f}", w['n'],
                f"{w['seq']}/{w['batch']}   {w['mode']}   Флаги {w['flags']}")
    return w['seq'],label,f"{w['hz']/1e6:.5f}",f"{w['duration_us']/1000:.2f}",count,detail

class Stream:
    """Frame first. Never search for W83 inside a verified ADC payload."""
    def __init__(self):
        self.b = bytearray()
        self.windows = Windows()
        self.good = self.skip = self.errors = 0
        self.last = ''
        self.air_seq = None
        self.air_gaps = 0

    def feed(self, chunk, final=False):
        b = self.b
        b.extend(chunk)
        while b:
            pos = [i for i in (b.find(b'\x57\x83'), b.find(b'AIRREC')) if i >= 0]
            cut = min(pos) if pos else (len(b) if final else max(0,len(b)-7))
            self.skip += cut
            del b[:cut]
            if not pos:
                break
            air = b.startswith(b'AIRREC')
            size = None
            if len(b) >= 8:
                if not air:
                    size = b[3]+10
                    if b[3] not in {1:(18,),2:range(8,97),3:(5,29),4:(6,),5:(24,)}.get(b[2],()):
                        size = 0
                elif b[:8] == b'AIRREC3\n':
                    if len(b) >= 32:
                        h = 58 if b[28] & 4 else 50
                        if len(b) >= h:
                            length = int.from_bytes(b[29:32],'little')
                            size = h+length+2 if length <= 204800 and (
                                binascii.crc_hqx(b[:h-2],65535)==int.from_bytes(b[h-2:h],'little')) else 0
                elif b[:8] == b'AIRREC2\n':
                    if len(b) >= 80:
                        n,cap,rows,step = struct.unpack_from('<4H',b,28)
                        size = 82+n*3//2+rows*16 if (10<=step<=48 and n<=cap<=65408 and
                            n%128==0 and rows==(n+step-1)//step) else 0
                else:
                    size = 0
            if size is None or len(b)<size:
                if not final:
                    break
                size = 0
            packet = b[:size]
            if air:
                decoded = next(frames(packet),None) if size else None
                if decoded:
                    m, frame = decoded
                    if self.air_seq is not None and m['seq'] not in (1,self.air_seq+1):
                        self.air_gaps += 1
                    self.air_seq = m['seq']
                    records = [dict(metadata(m),source='AIR')]
                    key = 'air'
                else:
                    size = 0
            elif size and binascii.crc_hqx(packet[:-2],65535)==int.from_bytes(packet[-2:],'little'):
                frame = packet
                records = list(self.windows.feed(packet))
                key = 'windows'
            else:
                size = 0
            if not size:
                self.skip += 1
                self.errors += 1
                del b[0]
                continue
            del b[:size]
            self.good += 1
            if records:
                self.last = records[-1]['source']
            yield key,frame,records


def collect(source, folder, stop, send):
    from contextlib import ExitStack
    decoder = Stream()
    total = 0
    counts = dict(TMR=0,AIS=0,AIR=0)
    recent = deque(maxlen=400)
    last = 0
    live = isinstance(source, tuple)
    files = {}
    with ExitStack() as stack:
        if live:
            import serial
            inp = stack.enter_context(serial.Serial(*source, timeout=.08))
            folder.mkdir(parents=True, exist_ok=True)
            stem = folder / datetime.now().strftime('RT880G-%Y%m%d-%H%M%S-%f')
            raw = stack.enter_context(stem.with_suffix('.raw').open('xb'))
        else:
            inp = stack.enter_context(source.open('rb'))

        def consume(chunk, final=False):
            for key, frame, records in decoder.feed(chunk,final):
                if live:
                    if key not in files:
                        name = stem.with_name(stem.name+'-'+key)
                        files[key] = (stack.enter_context(name.with_suffix('.bin').open('xb')),
                                      stack.enter_context(name.with_suffix('.jsonl').open('x',encoding='utf8')))
                    archive, js = files[key]
                    archive.write(frame)
                    for w in records:
                        js.write(json.dumps(w,ensure_ascii=False)+'\n')
                for w in records:
                    if w['source'] != 'EVENT':
                        counts[w['source']] += 1
                        recent.append(w)

        def publish(final=False):
            d = decoder.windows
            if not total:
                label = 'Нет данных' if final else 'Ожидание данных'
            elif not decoder.good:
                label = ('Нет корректных кадров. Проверьте скорость и соединение.'
                         if final or decoder.skip else 'Ожидание полного кадра')
            else:
                label = '  '.join(f'{k} {v}' for k,v in counts.items() if v) or 'Служебные кадры'
                label += f'   Разрывы {d.gaps+decoder.air_gaps}   Потери {d.drops}   Неполные {d.broken}'
            send(('rows',list(recent),f'{total:,} Б    {label}    Пропущено {decoder.skip} Б'))
            recent.clear()
            if live:
                raw.flush()
                for pair in files.values():
                    for f in pair:
                        f.flush()
        try:
            while not stop.is_set():
                chunk = inp.read(min(8192,inp.in_waiting or 1) if live else 32768)
                if not chunk and not live:
                    break
                total += len(chunk)
                if live:
                    raw.write(chunk)
                consume(chunk)
                if time.monotonic()-last > .2:
                    publish()
                    last = time.monotonic()
            consume(b'', True)
        finally:
            if decoder.windows.pending is not None:
                decoder.windows.broken += 1
            publish(True)
    if live and not decoder.skip:
        Path(raw.name).unlink()
    if live and decoder.skip:
        return 'Исходный поток сохранён в '+str(raw.name)
    return 'Запись остановлена' if live or stop.is_set() else 'Чтение завершено'

class App:
    def __init__(self, root):
        self.root = root
        root.title('RT-880G   /   Телеметрия  1.1')
        root.geometry('1000x585')
        root.minsize(890,450)
        self.stop = threading.Event()
        self.q = queue.SimpleQueue()
        self.rows = deque(maxlen=400)
        self.running = self.closing = False
        self.path = tk.StringVar(value=str(Path.home()/'RT880G'))
        self.status = tk.StringVar(value='Выберите порт и скорость станции или откройте файл.')
        self.stats = tk.StringVar()
        toolbar = ttk.Frame(root,padding=10)
        toolbar.pack(fill='x')
        def combo(values,width):
            c=ttk.Combobox(toolbar,values=values,state='readonly',width=width)
            c.pack(side='left',padx=4)
            if values:
                c.current(0)
            return c
        ttk.Label(toolbar,text="Порт").pack(side="left")
        self.port = combo([],11)
        refresh = ttk.Button(toolbar,text='Обновить',command=self.refresh)
        refresh.pack(side='left')
        ttk.Label(toolbar,text="Скорость").pack(side="left",padx=5)
        self.speed = combo(['460800','230400','115200','57600','38400','19200','9600'],9)
        self.run = ttk.Button(toolbar,text='Старт',command=self.start)
        self.run.pack(side='left',padx=6)
        self.halt = ttk.Button(toolbar,text='Стоп',state='disabled',command=self.stop.set)
        self.halt.pack(side='left')
        op = ttk.Button(toolbar,text='Открыть файл',command=self.open)
        op.pack(side='right')
        line=ttk.Frame(root,padding=(14,0,14,8))
        line.pack(fill='x')
        directory=ttk.Button(line,text='Папка…',command=self.folder)
        directory.pack(side='left')
        ttk.Label(line,textvariable=self.path).pack(side='left',padx=8)
        self.controls = [self.port,refresh,self.speed,self.run,op,directory]
        line=ttk.Frame(root,padding=(14,4))
        line.pack(fill='x')
        ttk.Label(line,text='Двойной щелчок открывает все поля окна').pack(side='right')
        body=ttk.Frame(root,padding=10)
        body.pack(fill='both',expand=True)
        cols=('№','Канал','МГц','мс','Отсчёты','Результат')
        self.table=ttk.Treeview(body,columns=cols,show='headings',selectmode='browse')
        for name,width in zip(cols,(58,85,105,82,85,400)):
            self.table.heading(name,text=name)
            self.table.column(name,width=width,stretch=name==cols[-1],anchor='w' if name==cols[-1] else 'center')
        scroll=ttk.Scrollbar(body,command=self.table.yview)
        scroll.pack(side='right',fill='y')
        self.table.configure(yscrollcommand=scroll.set)
        self.table.pack(fill='both',expand=True)
        self.table.tag_configure('AIS',background='#def0fc')
        self.table.tag_configure('AIR',background='#e1f4ec')
        self.table.bind('<Double-1>',self.detail)
        for v in (self.stats,self.status):
            ttk.Label(root,textvariable=v,padding=(14,5)).pack(fill='x')
        self.refresh()
        root.protocol('WM_DELETE_WINDOW',self.close)
        root.after(100,self.poll)

    def refresh(self):
        try:
            from serial.tools import list_ports
            ports = [p.device for p in list_ports.comports()]
            self.port['values'] = ports
            if self.port.get() not in ports:
                self.port.set(ports[0] if ports else '')
        except ImportError:
            self.status.set('Для COM нужен pyserial. Чтение файлов доступно.')

    def folder(self):
        p = filedialog.askdirectory()
        if p:
            self.path.set(p)

    def open(self):
        name=filedialog.askopenfilename(filetypes=[('RT-880G','*.bin *.raw *.w83 *.wire'),('Все','*')])
        if name:
            self.start(Path(name))

    def start(self,path=None):
        if self.running:
            return
        if not path and not self.port.get():
            messagebox.showwarning('COM','Подключите станцию и нажмите «Обновить».')
            return
        self.running=True
        self.stop.clear()
        self.rows.clear()
        self.render()
        for c in self.controls:
            c.state(['disabled'])
        self.halt.state(['!disabled'])
        source=path or (self.port.get(),int(self.speed.get()))
        folder=Path(self.path.get())
        self.status.set(f'Чтение {path}' if path else f'Запись {source[0]} → {folder}')
        def worker():
            try:
                result=collect(source,folder,self.stop,self.q.put)
                self.q.put(('end',result))
            except Exception as e:
                self.q.put(('end',str(e)))
        threading.Thread(target=worker,daemon=False).start()

    def poll(self):
        changed=False
        while not self.q.empty():
            item=self.q.get()
            if item[0]=='rows':
                self.rows.extend(item[1])
                self.stats.set(item[2])
                changed |= bool(item[1])
            else:
                self.running=False
                self.status.set(item[1])
                self.halt.state(['disabled'])
                for c in self.controls:
                    c.state(['!disabled'])
        if self.closing and not self.running:
            self.root.destroy()
            return
        if changed:
            self.render()
        self.root.after(100,self.poll)

    def render(self):
        self.table.delete(*self.table.get_children())
        self.shown={}
        for w in reversed(self.rows):
            k=self.table.insert('','end',values=describe(w),tags=(w['source'],))
            self.shown[k]=w

    def detail(self,event):
        w=self.shown.get(self.table.identify_row(event.y))
        if w:
            top=tk.Toplevel(self.root)
            top.title(f"{w['source']}  № {w['seq']}")
            text=tk.Text(top,width=76,height=28)
            text.pack(fill='both',expand=True)
            text.insert('1.0',json.dumps(w,ensure_ascii=False,indent=2))
            text.configure(state='disabled')

    def close(self):
        self.closing=True
        self.stop.set()

if __name__ == '__main__':
    window=tk.Tk()
    App(window)
    window.mainloop()
