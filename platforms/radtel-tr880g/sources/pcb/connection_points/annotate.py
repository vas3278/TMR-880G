#!/usr/bin/env python3
"""Deterministic marking of existing photographs. No generative retouching.
Run from any folder with Pillow and DejaVu Sans installed. Restore original JPEGs first if necessary.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import math
ROOT=Path(__file__).resolve().parent.parent
OUT=Path(__file__).resolve().parent
FONT='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
BOLD='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
BG='#101b26'; WHITE='#f5f7fa'; MUTED='#c5d3df'; CYAN='#5ce8ff'; YEL='#ffd24c'; RED='#ff7074'
def font(n,b=False): return ImageFont.truetype(BOLD if b else FONT,n)
def line(d,xy,color,w=4):
    d.line(xy,fill='#101b26',width=w+4,joint='curve');d.line(xy,fill=color,width=w,joint='curve')
def tag(d,pt,label,color,where,r=13):
    x,y=pt; tx,ty=where
    f=font(24,True); box=d.textbbox((0,0),label,font=f); ww=box[2]+18; hh=36
    # Connect label to the outside of a small ring; keep the exact image pixels unobscured at center.
    dx=tx-x;dy=ty-y;ln=math.hypot(dx,dy) or 1
    p=(x+dx/ln*r,y+dy/ln*r)
    q=(tx,ty)
    line(d,[p,q],color,3)
    d.ellipse((x-r-2,y-r-2,x+r+2,y+r+2),outline=BG,width=5)
    d.ellipse((x-r,y-r,x+r,y+r),outline=color,width=3)
    d.rounded_rectangle((tx-ww/2,ty-hh/2,tx+ww/2,ty+hh/2),radius=6,fill=BG,outline=color,width=2)
    d.text((tx,ty),label,font=f,fill=color,anchor='mm')
def base(im,title,sub,notes,header=110):
    w=im.width; h=im.height; outf=Image.new('RGB',(w,h+header+60+len(notes)*43),BG); d=ImageDraw.Draw(outf)
    d.text((24,16),title,font=font(34,True),fill=WHITE);d.text((24,65),sub,font=font(23),fill=MUTED)
    outf.paste(im,(0,header)); yy=header+h+17
    for col,t in notes:
        d.text((24,yy),t,font=font(24),fill=col); yy+=43
    return outf,d,header
NOTES=[(CYAN,'Голубой — выводы / метки ориентации; красный — PAOUT, НЕ подключать.'),
       (YEL,'A1/A2 — контакты белого элемента A; B1/B2 — кандидаты контактов L400.'),
       (YEL,'B3/B4 — два контакта кандидата C461; B4 — кандидат свободного входа.'),
       (MUTED,'До пайки: прозвонить A2–A15, A1–A_RXRF; B2–B15, B1–B3; проверить B4 и защиту при TX.'),
       (MUTED,'RT-880, не идентифицированная ревизия RT-880G. Источник: фото UB5MCD/R3MDG.')]
def rf(im,filename,subtitle,pts):
    out,d,h=base(im,'ВЧ-входы BK4819 A/B — карта проверки',subtitle,NOTES)
    for (p,l,c,t,r) in pts:tag(d,(p[0],p[1]+h),l,c,(t[0],t[1]+h),r)
    out.save(OUT/filename,optimize=True)
# Existing high-resolution unbiased crops from 18-18-30.
im=Image.open(ROOT/'crops/BK4819_A_B.png').convert('RGB')
rf(im,'01_RF_points_view1.png','18-18-30 • основной ракурс • все жёлтые точки — кандидаты',[
((240,161),'A1',YEL,(211,53),17),((329,163),'A2',YEL,(365,72),15),
((386,260),'A15',CYAN,(414,408),10),((319,310),'A17',RED,(247,340),11),
((1134,184),'B1',YEL,(1123,69),17),((1228,183),'B2',YEL,(1242,66),17),
((1057,194),'B3',YEL,(960,119),12),((1057,246),'B4',YEL,(958,256),12),
((1220,267),'B15',CYAN,(1285,409),10),((1151,315),'B17',RED,(1082,341),11),
((1411,314),'B8',CYAN,(1472,361),10),((1455,489),'метка 1',CYAN,(1505,531),12),
((620,487),'метка 1',CYAN,(562,572),12)])
# Independent third photographic angle. Coordinates refer to the unscaled original.
p='2025-05-24 18-20-54_1748208409406.JPG'
src=(ROOT/'originals'/p) if (ROOT/'originals'/p).exists() else (ROOT/'restored_originals'/p)
im=Image.open(src).crop((4872,3076,6437,3691)).convert('RGB')
# Upscale only for label legibility, not for new evidence.
factor=1.25; im=im.resize((round(im.width*factor),round(im.height*factor)),Image.Resampling.LANCZOS)
pts=[((160,76),'A1',YEL,(120,17),13),((245,78),'A2',YEL,(260,24),13),((291,170),'A15',CYAN,(323,295),8),((230,212),'A17',RED,(178,239),8),
((969,109),'B1',YEL,(978,29),13),((1056,113),'B2',YEL,(1075,31),13),
((905,119),'B3',YEL,(834,74),10),((905,175),'B4',YEL,(835,184),10),((1055,187),'B15',CYAN,(1100,309),8),((994,232),'B17',RED,(929,260),8),((1233,231),'B8',CYAN,(1300,270),8),((1270,393),'метка 1',CYAN,(1320,434),10),((506,380),'метка 1',CYAN,(470,450),10)]
rf(im,'02_RF_points_view3.png','18-20-54 • другой ракурс • сопоставление тех же площадок',[(tuple(round(x*factor) for x in p),l,c,tuple(round(x*factor) for x in t),round(r*factor)) for p,l,c,t,r in pts])
# Analog path: both empty pads and actual QFN pin reference, plus MCU bottom lead row.
b=Image.open(ROOT/'crops/BK4819_A_B.png').crop((1100,170,1650,545)).convert('RGB'); b=b.resize((1100,750),Image.Resampling.LANCZOS)
m=Image.open(ROOT/'crops/AT32F423.png').convert('RGB'); m=m.resize((832,900))
out=Image.new('RGB',(2010,1190),BG);d=ImageDraw.Draw(out)
d.text((24,15),'Аналоговый выход B → PA6 — карты прозвонки',font=font(36,True),fill=WHITE)
d.text((24,64),'18-18-30 • C433 — предполагаемая позиция, не подтверждённая электрически',font=font(24),fill=MUTED)
out.paste(b,(20,125)); out.paste(m,(1155,125))
for p,l,c,t,r in [((1411,314),'B8 EARO',CYAN,(1465,372),10),((1483,235),'X1',YEL,(1465,201),14),((1540,235),'X2',YEL,(1560,202),14),((1455,489),'метка 1',CYAN,(1515,523),12)]:
    f=lambda p:(20+(p[0]-1100)*2,125+(p[1]-170)*2)
    tag(d,f(p),l,c,f(t),r*2)
# MCU bottom lead positions are at x246,270,294,318,342,367,390,...
for p,l,t,r in [((183,190),'метка 1',(109,153),14),((246,688),'17',(194,733),9),((342,688),'PA5 / 21',(230,780),9),((367,688),'PA6 / 22',(367,741),9),((390,688),'PA7 / 23',(550,810),9)]:
    f=lambda p:(1155+p[0],125+p[1]);tag(d,f(p),l,CYAN,f(t),r)
d.text((24,920),'X1/X2: прозвонить обе площадки к B8.',font=font(28,True),fill=YEL)
d.text((24,962),'Если это C433, одна площадка будет на EARO.',font=font(22),fill=MUTED)
d.text((24,1002),'Не считать вторую свободной до проверки её сети.',font=font(22),fill=MUTED)
d.text((24,1082),'PA6 — шестой вывод нижнего ряда слева (LQFP64 №22). PA5 оставить штатным.',font=font(24),fill=CYAN)
d.text((24,1126),'1,5 кОм — последовательный резистор, не источник смещения. Проверить DC, амплитуду и полосу EARO.',font=font(23),fill=MUTED)
out.save(OUT/'03_EARO_PA6_points.png',optimize=True)
# Context only: source overview.
im=Image.open(ROOT/'crops/board_preview_1500.jpg').convert('RGB');out,d,h=base(im,'Обзор платы RT-880','18-18-30 • ориентиры для поиска двух точек и MCU',[(MUTED,'ВЧ-цепи — см. 01 и 02. EARO и PA6 — см. 03.'),(MUTED,'Фотография связанной модели, не доказательство одинаковой разводки RT-880G.')])
for p,l,c,t,r in [((816,549),'BK4819 A',CYAN,(760,416),30),((952,550),'BK4819 B',CYAN,(1024,413),30),((704,749),'AT32F423',CYAN,(673,865),48),((113,603),'K200?',YEL,(230,458),46)]:tag(d,(p[0],p[1]+h),l,c,(t[0],t[1]+h),r)
out.save(OUT/'04_board_overview.png',optimize=True)
