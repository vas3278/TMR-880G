"""Structural check, not a board verification or permission to drive GPIO."""
import json
import re
from pathlib import Path
def check(m):
    pins={}
    errors=[]
    def add(role,p):
        if p is None:return
        match=re.fullmatch(r"(P[A-F](?:[0-9]|1[0-5]))(?: candidate)?",p)
        if not match:
            errors.append(f"INVALID PIN {role}: {p}");return
        pin=match[1]
        if pin in pins:errors.append(f"PIN CONFLICT {pin}: {pins[pin]} vs {role}")
        pins[pin]=role
    s=m["signals"]
    for key in ("serial_data_out","serial_clock","serial_data_in","serial_select","ptt"):
        add(key,s[key]["pin"])
    for direction in ("inputs","outputs"):
        for i,p in enumerate(s["keyboard"][direction]):add(f"keyboard.{direction}[{i}]",p)
    for name,fields in {"tft":("clock","mosi","cs","dc","reset"),"gps":("rx_pin","power_pin"),"nor":("clock","miso","mosi","cs"),"hf_receiver":("scl","sda")}.items():
        for f in fields:add(f"{name}.{f}",s[name].get(f))
    if not s["tft"]["reset"]:add("tft.reset_candidate",s["tft"].get("reset_candidate"))
    for name,b in m["bk4819"]["buses"].items():
        for f in ("scn","scl","sda"):add(f"bk4819.{name}.{f}",b[f])
    for key in ("side_adc","battery_adc","rf_switch","audio_mute"):
        if s.get(key):add(key,s[key]["pin"])
    for key in ("tx","rx"):add("cable_uart."+key,s["cable_uart"][key])
    for group in ("indicators","controls"):
        for key,v in s[group].items():add(group+"."+key,v["pin"])
    ranges=s["side_adc"]["ranges"]
    for i,v in enumerate(ranges):
        if not 0<=v["min"]<=v["max"]<=4095:errors.append(f"ADC RANGE INVALID {v}")
        for w in ranges[:i]:
            if max(v["min"],w["min"])<=min(v["max"],w["max"]):errors.append(f"ADC RANGE CONFLICT {v['key']} vs {w['key']}")
    k=s["keyboard"]
    if len(k["keys"])!=16 or sorted(v["code"] for v in k["keys"])!=list(range(16)):errors.append("KEY MAP: expected all 16 distinct codes")
    for i,v in enumerate(k["keys"]):
        if i>=16:break
        if int(v["mask"],16)!=1<<i or v["input"]!=k["inputs"][i%4] or v["output"]!=k["outputs"][i//4] or k["scan_mask_to_code"].get(v["mask"])!=v["code"]:
            errors.append(f"KEY MAP mismatch at index {i}: {v}")
    blockers=[f"UNRESOLVED {name}" for name in ("pa_enable","rf_switch","audio_mute") if not s[name]]
    blockers += [f"UNRESOLVED gps.{name}" for name in ("rx_pin","tx_pin","power_pin") if not s["gps"][name]]
    blockers += ["UNRESOLVED "+x for x in m.get("unresolved",[])]
    if not m["verified_on_board"]:blockers.append("NO BOARD VERIFICATION")
    if m["allow_active_gpio"] and (errors or blockers):errors.append("UNSAFE active GPIO permission")
    return errors,blockers
if __name__=="__main__":
    import copy
    m=json.loads((Path(__file__).resolve().parent.parent/"hw-map.json").read_text())
    e,b=check(m)
    for msg in e+b:print(msg)
    bad=copy.deepcopy(m);bad["signals"]["tft"]["clock"]="PB10"
    assert any("PIN CONFLICT PB10" in msg for msg in check(bad)[0])
    bad=copy.deepcopy(m);bad["signals"]["side_adc"]["ranges"][1]["min"]=1999
    assert any("ADC RANGE CONFLICT" in msg for msg in check(bad)[0])
    assert not e, e
    print("PASS: map structure and negative conflict test; hardware blockers remain",len(b))
