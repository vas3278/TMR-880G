"""RT880G host geometry contract; no firmware rendering or hardware access."""
import itertools
import json

W,H=240,320
MAX_ZONES=32

def layout(screen):
    # field, x, y, width, height, max chars at fixed pitch (8 or 16)
    a=[("count",4,4,24,16,3),("power_notice",32,4,40,16,5),
       ("algorithm",76,4,32,16,4),("code",112,4,48,16,6),
       ("gps",164,4,24,16,3),("ais",192,4,24,16,3),
       ("battery",220,4,16,16,0)]
    if screen=="all":
        for i in range(3):
            y=26+92*i
            a += [(f"v{i}.id",4,y,16,16,2),
                  (f"v{i}.mode",24,y,172,16,21),
                  (f"v{i}.primary",4,y+20,192,24,12),
                  (f"v{i}.sql",4,y+49,32,16,4),
                  (f"v{i}.state_age",40,y+49,152,16,19),
                  (f"v{i}.rssi",204,y,32,78,0)]
    elif screen in ("detail","detail_duplex","detail_input"):
        # All three VRS remain visible, in fixed A/B/C order.
        for i in range(3):
            y=26+92*i
            a += [(f"v{i}.id_state",4,y,48,16,6),
                  (f"v{i}.short_name",4,y+23,48,16,6),
                  (f"v{i}.rssi",4,y+45,48,30,0)]
        a += [("name",64,26,112,16,14),("dbm",180,26,56,16,7)]
        if screen=="detail_input":
            a += [("input_kind",64,58,172,16,21),
                  ("input",64,84,172,24,10),
                  ("input_help",64,120,172,16,21)]
        elif screen=="detail_duplex":
            a += [("rx_label",64,54,172,16,21),("rx",64,74,172,24,10),
                  ("tx_label",64,110,172,16,21),("tx",64,130,172,24,10)]
        else:
            a += [("rx",64,74,172,24,10),("simplex_rx_only",64,110,172,16,21)]
        if screen!="detail_input":
            a += [("mod_sql",64,174,172,16,21),
                  ("rcode",64,200,172,16,21),("tcode",64,222,172,16,21),
                  ("history",64,248,172,16,21)]
    elif screen in ("menu","submenu"):
        if screen=="submenu":
            a += [("parent",4,26,96,16,12)]
        for i in range(4 if screen=="menu" else 3):
            y=26+62*i if screen=="menu" else 88+62*i
            a += [(f"menu{i}",4,y,96,16,12)]
        a += [("value",108,26,128,24,8)]
        for i in range(4):
            a += [(f"preview{i}",108,66+48*i,128,16,16)]
    elif screen=="search":
        # Search is intentionally unchanged in this alignment.
        for i,n in enumerate(("target","mmsi","distance","bearing","relative","closing","gps","age","alarm","watch")):
            a += [(f"search.{n}",4,26+i*27,232,16,29)]
    else:
        raise ValueError(screen)
    a += [("footer",4,302,232,16,29)]
    return a

def errors(screen, items):
    out=[]
    if len(items)>MAX_ZONES: out.append(f"{screen}: more than {MAX_ZONES} fields")
    if len({a[0] for a in items})!=len(items): out.append(f"{screen}: duplicate field")
    for n,x,y,w,h,chars in items:
        if min(x,y)<0 or min(w,h)<=0 or x+w>W or y+h>H:
            out.append(f"{screen}: {n} outside {W}x{H}: {x,y,w,h}")
        cell=16 if h==24 else 8
        if chars*cell>w: out.append(f"{screen}: {n} text {chars} x {cell}px > {w}px")
    for (n,x,y,w,h,_),(m,X,Y,W2,H2,_) in itertools.combinations(items,2):
        dx=min(x+w,X+W2)-max(x,X);dy=min(y+h,Y+H2)-max(y,Y)
        if dx>0 and dy>0: out.append(f"{screen}: {n} overlaps {m}: {dx}x{dy}px")
    return out

def main():
    screens={s:layout(s) for s in ("all","detail","detail_duplex","detail_input","menu","submenu","search")}
    err=[e for s,a in screens.items() for e in errors(s,a)]
    assert errors("negative",[("A",0,0,16,16,2),("B",8,8,16,16,2)])
    assert errors("negative",[("A",0,0,16,16,3)])
    for name in ("detail","detail_duplex","detail_input"):
        fields={a[0] for a in screens[name]}
        assert all(f"v{i}.id_state" in fields and f"v{i}.rssi" in fields for i in range(3))
    assert {"rx","tx","dbm"} <= {a[0] for a in screens["detail_duplex"]}
    assert "tx" not in {a[0] for a in screens["detail"]}
    report={"resolution":[W,H],"status":"FAIL" if err else "PASS","screens":{s:len(a) for s,a in screens.items()},"errors":err,"scope":"host geometry, field capacity and fixed VRS presence only; no glyph, renderer or hardware validation"}
    print(json.dumps(report,ensure_ascii=False,indent=2))
    return bool(err)
if __name__=="__main__": raise SystemExit(main())
