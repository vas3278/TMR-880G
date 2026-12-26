"""RT880G field geometry contract. Native pixel/queue tests: ui-preview.sh.
AIS monitor/target rows and SEARCH are planned geometry, not hardware acceptance.
"""
import itertools
import json

W,H=240,320
MAX_ZONES=32
AIS_Y=228
AIS_ROW=46
STATUS_H=32
CONTENT_Y=36
CARD_H=64
MENU_H=30
OPERATIVE=('all','detail','detail_duplex','detail_input','ais_monitor')

def ais_row(prefix,y):
    return [(prefix+'.name',8,y+2,184,18,20),
            (prefix+'.category',8,y+24,39,12,5),
            (prefix+'.time_cpa',49,y+24,50,12,7),
            (prefix+'.sog',101,y+24,44,12,7),
            (prefix+'.distance',147,y+24,49,12,7),
            (prefix+'.bearing',200,y+2,32,40,0)]

def footer():
    return ais_row('ais0',AIS_Y)+ais_row('ais1',AIS_Y+AIS_ROW)

def pitch(n,h):
    if n.startswith("status."): return 12
    if h==7: return 6
    if n.endswith('.name') and n.startswith(('ais','list')): return 9
    if n.endswith('.sog'): return 6
    if n.endswith(('.category','.time_cpa','.distance')): return 7
    return 16 if h==24 else 8

def zone_count(items):
    def logical(n):
        if n.startswith(('ais0.','ais1.','list')): return n.split('.')[0]
        if n in ('status.count','status.power','status.mode'): return 'status.top'
        if n in ('status.gps','status.ais','status.code'): return 'status.nav'
        return n
    return len({logical(n) for n,*_ in items})

def layout(screen):
    # field, x, y, width, height, max chars at fixed pitch (8 or 16)
    if screen in ("search","ais_list"):
        # Planned screens remain unchanged, not implemented by this renderer.
        a=[("status",4,1,140,14,14),("code",144,4,40,7,5),
           ("gps_ais",4,16,124,7,20),("battery",128,16,52,7,4),
           ("tx_indicator",184,0,56,24,2)]
    else:
        a=[("status.count",2,1,36,14,3),("status.power",45,1,48,14,4),
           ("status.mode",96,1,48,14,4),("status.notice",148,1,60,14,5),
           ("status.tx",208,0,32,16,2),("status.gps",2,17,84,14,7),
           ("status.ais",88,17,48,14,4),("status.code",144,17,60,14,5),
           ("battery",204,16,36,16,0),("status_separator",0,32,240,4,0)]
    if screen=="all":
        for i in range(3):
            y=CONTENT_Y+CARD_H*i
            a += [(f"v{i}.id",12,y+3,16,14,1),
                  (f"v{i}.mode",32,y+3,196,14,16),
                  (f"v{i}.primary",12,y+19,174,28,9),
                  (f"v{i}.state_age",188,y+19,36,14,3),
                  (f"v{i}.sql",188,y+34,36,14,2),
                  (f"v{i}.rssi",220,y+48,16,16,0)]
    elif screen in ("detail","detail_duplex","detail_input","ais_monitor"):
        # All three VRS remain visible, in fixed A/B/C order.
        for i in range(3):
            y=CONTENT_Y+CARD_H*i
            a += [(f"v{i}.id",10,y+4,16,14,1),
                  (f"v{i}.state_age",26,y+7,27,7,3),
                  (f"v{i}.short_name",8,y+25,44,14,5),
                  (f"v{i}.rssi",40,y+48,16,16,0)]
        if screen=="ais_monitor":
            a += [("plot_range",60,36,64,16,8),("plot_horizon",124,36,64,16,8),
                  ("plot_orientation",188,36,48,16,6),("plot",60,56,176,164,0)]
            return a+footer()
        a += [("name",66,41,108,14,12),("dbm",180,38,60,14,5),
              ("dbm_unit",180,54,60,7,3),("raw",180,65,60,7,8)]
        if screen=="detail_input":
            a += [("input_kind",66,80,168,7,20),("input",66,93,168,21,9),
                  ("input_help",66,210,168,12,20)]
        elif screen=="detail_duplex":
            a += [("rx_label",66,80,168,7,20),("rx",66,93,168,21,9),
                  ("tx_label",66,122,168,7,20),("tx",66,135,168,21,9)]
        else:
            a += [("rx",66,93,168,21,9),("simplex_rx_only",66,135,168,21,10)]
        if screen!="detail_input":
            a += [("mod_sql_history",66,164,168,14,20),
                  ("rcode",66,184,168,14,20),("tcode",66,208,168,14,20)]
    elif screen=="ais_list":
        a += [("list_header",4,24,232,16,29)]
        for i in range(6): a += ais_row(f"list{i}",42+i*46)
        return a
    elif screen in ("menu","submenu"):
        if screen=="submenu":
            a += [("parent",9,44,94,14,11)]
        for i in range(8 if screen=="menu" else 7):
            y=CONTENT_Y+8+MENU_H*i if screen=="menu" else CONTENT_Y+8+MENU_H*(i+1)
            a += [(f"menu{i}",9,y,94,14,11)]
        # Eight invariant right-side blocks; root preview or selected value.
        for i in range(8):
            a += [(f"right{i}",118,CONTENT_Y+MENU_H*i,116,MENU_H,14)]
    elif screen=="search":
        # Search is intentionally unchanged in this alignment.
        for i,n in enumerate(("target","mmsi","distance","bearing","relative","closing","gps","age","alarm","watch")):
            a += [(f"search.{n}",4,26+i*27,232,16,29)]
    else:
        raise ValueError(screen)
    if screen in OPERATIVE: return a+footer()
    a += [("footer",4,302,232,16,29)]
    return a

def errors(screen, items):
    out=[]
    if zone_count(items)>MAX_ZONES: out.append(f"{screen}: more than {MAX_ZONES} logical zones")
    if len({a[0] for a in items})!=len(items): out.append(f"{screen}: duplicate field")
    for n,x,y,w,h,chars in items:
        if min(x,y)<0 or min(w,h)<=0 or x+w>W or y+h>H:
            out.append(f"{screen}: {n} outside {W}x{H}: {x,y,w,h}")
        cell=pitch(n,h)
        if chars*cell>w: out.append(f"{screen}: {n} text {chars} x {cell}px > {w}px")
    for (n,x,y,w,h,_),(m,X,Y,W2,H2,_) in itertools.combinations(items,2):
        dx=min(x+w,X+W2)-max(x,X);dy=min(y+h,Y+H2)-max(y,Y)
        if dx>0 and dy>0: out.append(f"{screen}: {n} overlaps {m}: {dx}x{dy}px")
    return out

def main():
    screens={s:layout(s) for s in ("all","detail","detail_duplex","detail_input","menu","submenu","search","ais_monitor","ais_list")}
    err=[e for s,a in screens.items() for e in errors(s,a)]
    assert errors("negative",[("A",0,0,16,16,2),("B",8,8,16,16,2)])
    assert errors("negative",[("A",0,0,16,16,3)])
    for name in ("detail","detail_duplex","detail_input"):
        fields={a[0] for a in screens[name]}
        assert all(f"v{i}.id" in fields and f"v{i}.rssi" in fields for i in range(3))
    assert {"rx","tx","dbm"} <= {a[0] for a in screens["detail_duplex"]}
    assert "tx" not in {a[0] for a in screens["detail"]}
    for name in OPERATIVE:
        assert screens[name][-12:]==footer()
        assert all(y+h<=AIS_Y for _,x,y,w,h,c in screens[name][:-12])
    assert all(pitch(n,h)*c<=w for n,x,y,w,h,c in footer())
    monitor={n:(x,y,w,h,c) for n,x,y,w,h,c in screens["ais_monitor"]}
    for field,label in (("plot_range","R 0.5 NM"),("plot_horizon","T 10 min"),("plot_orientation","COG UP")):
        x,y,w,h,c=monitor[field]
        assert y+h<=56 and len(label)<=c and len(label)*pitch(field,h)<=w
    report={"resolution":[W,H],"status":"FAIL" if err else "PASS","screens":{s:len(a) for s,a in screens.items()},"errors":err,"logical_zones":{s:zone_count(a) for s,a in screens.items()},"scope":"host geometry and logical grouping only; no glyph, renderer, DMA zone allocation or hardware validation"}
    print(json.dumps(report,ensure_ascii=False,indent=2))
    return bool(err)
if __name__=="__main__": raise SystemExit(main())

