"""Annotated diagrams from actual LCD bytes, with source-coordinate callouts."""
import html

def annotated(data, crop, points):
    x0,y0,w,h=crop
    scale=5
    width=max(w*scale+40,680)
    left=(width-w*scale)/2
    top=35
    height=h*scale+75
    out=[f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}"><rect width="{width}" height="{height}" fill="white"/><g transform="translate({left} {top}) scale({scale})" shape-rendering="crispEdges"><rect width="{w}" height="{h}" fill="#b5c99b"/><g fill="#17251a">']
    for y in range(y0,y0+h):
        for x in range(x0,x0+w):
            if data[y//8*128+x] & (1<<(y%8)):
                out.append(f'<rect x="{x-x0}" y="{y-y0}" width="1" height="1"/>')
    out.append('</g></g>')
    for number,x,y,side,offset in points:
        px=left+(x-x0)*scale;py=top+(y-y0)*scale
        cy=15 if side=="top" else height-17
        cx=px+offset
        out.append(f'<path d="M{px} {py} L{cx} {cy}" stroke="#a13226" fill="none"/><circle cx="{px}" cy="{py}" r="2" fill="#a13226"/><circle cx="{cx}" cy="{cy}" r="11" fill="#fff" stroke="#a13226"/><text x="{cx}" y="{cy+4}" text-anchor="middle" font-family="sans-serif" font-size="12" fill="#a13226">{number}</text>')
    return "".join(out)+"</svg>"

def build_overview(r, output):
    import ctypes as C
    r.manual_overview.argtypes=[C.c_uint]
    r.manual_overview.restype=C.POINTER(C.c_uint8)
    data=[bytes(r.manual_overview(i)[:1024]) for i in range(10)]
    diagrams=[
      ("overview",(0,0,128,64),[(1,8,4,"top",0),(2,35,4,"top",0),(3,68,4,"top",0),(4,95,4,"top",0),(5,120,4,"top",0),(6,2,34,"bottom",0)]),
      ("row-detail",(0,26,128,18),[(7,4,30,"top",0),(8,21,34,"top",0),(9,45,34,"bottom",0),(10,120,30,"top",0),(11,108,39,"bottom",0),(12,91,39,"bottom",-12)]),
    ]
    for name,crop,points in diagrams:
        (output/(name+".svg")).write_text(annotated(data[0],crop,points),encoding="utf-8")
    from generate import svg
    for i,name in enumerate(("overview-idle","overview-rx","overview-tx","overview-off","overview-code","overview-single","overview-duplex","overview-age-minutes","overview-direct","overview-direct-input")):
        (output/(name+".svg")).write_text(svg(data[i]),encoding="utf-8")
