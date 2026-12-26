"""Vector menu maps, labels in the order of triple/menu.h and locale.h."""
from html import escape

def draw(path, title, groups):
    width=920
    rows=sum(max(1,len(children)) for _,_,children in groups)
    height=85+rows*31+len(groups)*12
    s=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" font-family="DejaVu Sans,sans-serif"><rect width="{width}" height="{height}" fill="white"/><text x="24" y="35" font-size="24" font-weight="bold" fill="#23483d">{escape(title)}</text>']
    y=65
    for name,desc,children in groups:
        h=max(1,len(children))*31
        s.append(f'<rect x="24" y="{y}" width="245" height="{h}" rx="7" fill="#e8efeb" stroke="#789488"/><text x="38" y="{y+22}" font-size="16" font-weight="bold" fill="#23483d">{escape(name)} — {escape(desc)}</text>')
        for i,(label,meaning) in enumerate(children):
            cy=y+i*31+15
            s.append(f'<path d="M269 {y+15} H289 V{cy} H308" stroke="#789488" fill="none"/><rect x="308" y="{cy-13}" width="588" height="27" rx="4" fill="#f4f6f5" stroke="#c3d0ca"/><text x="320" y="{cy+5}" font-size="15" font-weight="bold">{escape(label)}</text><text x="475" y="{cy+5}" font-size="15">{escape(meaning)}</text>')
        y+=h+12
    path.write_text("".join(s)+"</svg>",encoding="utf-8")

def build_trees(out):
    timing=[("SET","Установление"),("WIN","Окно измерений"),("HANG","Удержание"),("ZERO","Лимит SQL 0"),("DEPTH","Глубина")]
    draw(out/"menu-tree.svg","Главное меню — удерживать M",[
      ("CHAN","Каналы",[("NEW / EDIT","Создать / изменить запись"),("DEL","Удалить запись"),("NAME / RX / TX","Имя и частоты"),("MOD","Модуляция"),("RCODE / TCODE","Коды RX / TX"),("ROGER / SAVE","Сигнал окончания / запись")]),
      ("POWER","Мощность",[("LOW / MID / HIGH","Мощность по умолчанию")]),("SQL","Порог",[("0–9","SQL по умолчанию")]),("MIC","Микрофон",[("0–8","Усиление")]),
      ("DISP","Дисплей",[("LIGHT","Подсветка при сигнале"),("TIME","Время подсветки"),("LANG","Язык")]),
      ("LED","Индикатор",[("MODE","Режим"),("PULSE","Импульс"),("CYCLE","Цикл")]),("ENG","Инженерное",[("TYPE / STEP / AUTO","Тип, шаг, настройки AUTO"),("SYL / TOT / CAL","SYL, таймер TX, калибровки")]),("TM","Служебное",[("MODE","OFF / WINDOWS"),("UART","Скорость")])])
    draw(out/"menu-eng.svg","Инженерное меню ENG",[
      ("TYPE","Алгоритм",[("AUTO / SYL","Тип шумоподавления")]),("STEP","Шаг",[("2,5–100 кГц","Шаг частоты")]),("AUTO","Настройки",timing),("SYL","Настройки",timing),("TOT","Таймер TX",[("15–180 с","Ограничение передачи")]),
      ("CAL","Детектор",[("QBASE / QFAST","Пороги качества"),("GAIN","Вес GLITCH"),("STABN / STABG","Стабильность"),("HOLD / ADD","Порог удержания"),("MUTE / UNMUT","Приглушение / восстановление"),("AFMIN / BONUS","Оценка НЧ"),("AFTIM / RESET","Время НЧ / сброс"),("VGAIN / VOFF","RSSI VHF"),("MGAIN / MOFF","RSSI средний диапазон"),("UGAIN / UOFF","RSSI UHF"),("R-RST","Сброс RSSI")])])
