"""Small draw.io page builder for the HRoT_SoC diagrams (blocks, groups, wires, flowchart shapes)."""
import re
from xml.sax.saxutils import quoteattr

BG = "#DCE6F2"
SX, SY = 1.3, 1.25      # spread factor of positions and group sizes: block sizes stay, so the gaps grow
FONT = "fontFamily=Helvetica;"
# role -> (fill, stroke)
KIND = {
    "core": ("#D5E8D4", "#82B366"),
    "mem": ("#E1D5E7", "#9673A6"),
    "sha": ("#FFE6CC", "#D79B00"),
    "sec": ("#F8CECC", "#B85450"),
    "sys": ("#FFF2CC", "#D6B656"),
    "bus": ("#DAE8FC", "#6C8EBF"),
    "per": ("#DAE8FC", "#6C8EBF"),
    "neutral": ("#EEEEEE", "#999999"),
    "white": ("#FFFFFF", "#999999"),
    "ok": ("#D5E8D4", "#82B366"),
    "bad": ("#F8CECC", "#B85450"),
}
GROUP = {  # fill, stroke for containers
    "sec": ("#FDECEA", "#B85450"), "sys": ("#FFF8E1", "#D6B656"), "core": ("#EEF7EC", "#82B366"),
    "sha": ("#FFF3E6", "#D79B00"), "bus": ("#EEF3FB", "#6C8EBF"), "zone": ("#F4F7FB", "#5B6B7F"),
    "app": ("#FFF4D6", "#D6B656"), "root": ("#EAF1FA", "#1E3A8A"), "mem": ("#F3ECF7", "#9673A6"),
}
WIRE = {
    "n": ("#333333", False), "bus": ("#6C8EBF", False), "sec": ("#B85450", False), "sys": ("#B58B00", False),
    "sha": ("#D79B00", False), "mem": ("#9673A6", True), "irq": ("#2F6DB5", True), "dash": ("#555555", True),
    "core": ("#4C8B3B", False), "ok": ("#2E7D32", False), "bad": ("#C62828", False),
}


class Page:
    def __init__(self, name, w=1600, h=900, bg=BG):
        self.name, self.w, self.h, self.bg = name, int(w * SX), int(h * SY), bg
        self.cells = []
        self.geo = {}
        self.n = 2

    @staticmethod
    def _p(x, y):
        return round(x * SX), round(y * SY)

    def _id(self, k=None):
        if k:
            return k
        self.n += 1
        return "n%d" % self.n

    def group(self, title, x, y, w, h, kind="zone", key=None, dashed=True, size=14):
        f, s = GROUP[kind]
        x, y = self._p(x, y)
        w, h = round(w * SX), round(h * SY)
        st = (f"rounded=0;whiteSpace=wrap;html=1;fillColor={f};strokeColor={s};strokeWidth=2;"
              f"verticalAlign=top;fontSize={size};fontColor=#1F2937;{'dashed=1;' if dashed else ''}{FONT}")
        i = self._id(key)
        self.geo[i] = (x, y, w, h)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr("<b>%s</b>" % title)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    def block(self, name, desc, x, y, w=150, h=56, kind="bus", key=None, size=12, extra=""):
        f, s = KIND[kind]
        x, y = self._p(x, y)
        label = "<b>%s</b>" % name + ("<br>%s" % desc if desc else "")
        # a block grows when its text does not fit: about 7 px per character at 12 pt, 16 px per line
        plain = re.sub(r"<[^>]+>", "\n", name + "<br>" + (desc or ""))
        text_len = [len(t) for t in plain.split("\n") if t]
        lines = sum(max(1, -(-n // max(1, int((w - 16) / 7.0)))) for n in text_len)
        h = max(h, 16 * lines + 22)
        st = (f"rounded=0;whiteSpace=wrap;html=1;fillColor={f};strokeColor={s};strokeWidth=2;fontSize={size};spacing=6;"
              f"fontColor=#1F2937;{FONT}{extra}")
        i = self._id(key)
        self.geo[i] = (x, y, w, h)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    def cx(self, g, w):
        """unscaled x of a block of width w (real size) that is centred horizontally in group g"""
        x, y, gw, gh = self.geo[g]
        return (x + (gw - w) / 2.0) / SX

    def px(self, i, f):
        """x, in the unscaled coordinates that wire points use, at fraction f of the width of block i"""
        x, y, w, h = self.geo[i]
        return (x + f * w) / SX

    def py(self, i, f):
        x, y, w, h = self.geo[i]
        return (y + f * h) / SY

    def text(self, label, x, y, w=200, h=24, size=12, bold=False, color="#1F2937", align="left", key=None):
        x, y = self._p(x, y)
        st = (f"text;html=1;whiteSpace=wrap;strokeColor=none;fillColor=none;align={align};verticalAlign=middle;"
              f"fontSize={size};fontColor={color};{'fontStyle=1;' if bold else ''}{FONT}")
        i = self._id(key)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    # ---- flowchart shapes
    def term(self, label, x, y, w=170, h=44, kind="neutral", key=None):
        f, s = KIND[kind]
        x, y = self._p(x, y)
        st = (f"rounded=0;whiteSpace=wrap;html=1;fillColor={f};strokeColor={s};strokeWidth=2;fontSize=12;"
              f"fontColor=#1F2937;fontStyle=1;{FONT}")
        i = self._id(key)
        self.geo[i] = (x, y, w, h)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    def step(self, label, x, y, w=210, h=48, kind="bus", key=None):
        f, s = KIND[kind]
        x, y = self._p(x, y)
        st = (f"rounded=0;whiteSpace=wrap;html=1;fillColor={f};strokeColor={s};strokeWidth=2;fontSize=12;"
              f"fontColor=#1F2937;{FONT}")
        i = self._id(key)
        self.geo[i] = (x, y, w, h)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    def decision(self, label, x, y, w=210, h=84, key=None):
        x, y = self._p(x, y)
        st = (f"rhombus;whiteSpace=wrap;html=1;fillColor=#FFFFFF;strokeColor=#333333;strokeWidth=2;fontSize=12;"
              f"fontColor=#1F2937;{FONT}")
        i = self._id(key)
        self.geo[i] = (x, y, w, h)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    def io(self, label, x, y, w=210, h=48, kind="white", key=None):
        f, s = KIND[kind]
        x, y = self._p(x, y)
        st = (f"shape=parallelogram;perimeter=parallelogramPerimeter;whiteSpace=wrap;html=1;fillColor={f};strokeColor={s};"
              f"strokeWidth=2;fontSize=12;fontColor=#1F2937;{FONT}")
        i = self._id(key)
        self.geo[i] = (x, y, w, h)
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} vertex="1" parent="1">'
                          f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry"/></mxCell>')
        return i

    def wire(self, a, b, label="", kind="n", pts=None, exit=None, entry=None, dashed=None, key=None, width=2, lpos=None):
        color, dflt = WIRE[kind]
        dash = dflt if dashed is None else dashed
        ga, gb = self.geo.get(a), self.geo.get(b)
        if not pts and ga and gb:
            exit, entry = self._straight(ga, gb, exit, entry)
        pl = [list(self._p(*q)) for q in pts] if pts else []
        if pl and ga and exit:
            fx, fy = float(exit[0]), float(exit[1])
            if fx in (0.0, 1.0):
                pl[0][1] = ga[1] + fy * ga[3]
            elif fy in (0.0, 1.0):
                pl[0][0] = ga[0] + fx * ga[2]
        if pl and gb and entry:
            fx, fy = float(entry[0]), float(entry[1])
            if fx in (0.0, 1.0):
                pl[-1][1] = gb[1] + fy * gb[3]
            elif fy in (0.0, 1.0):
                pl[-1][0] = gb[0] + fx * gb[2]
        st = (f"edgeStyle=orthogonalEdgeStyle;rounded=0;html=1;endArrow=classic;strokeColor={color};strokeWidth={width};"
              f"fontSize=12;fontStyle=1;fontColor=#1F2937;labelBackgroundColor=#FFFFFF;spacing=6;{FONT}{'dashed=1;' if dash else ''}")
        if exit:
            st += "exitX=%s;exitY=%s;exitDx=0;exitDy=0;" % (exit[0], exit[1])
        if entry:
            st += "entryX=%s;entryY=%s;entryDx=0;entryDy=0;" % (entry[0], entry[1])
        i = self._id(key)
        g = '<mxGeometry %srelative="1" as="geometry">' % ('x="%s" ' % lpos if lpos is not None else "")
        if pl:
            g += '<Array as="points">' + "".join('<mxPoint x="%d" y="%d"/>' % (round(q[0]), round(q[1])) for q in pl) + "</Array>"
        g += "</mxGeometry>"
        self.cells.append(f'<mxCell id="{i}" value={quoteattr(label)} style={quoteattr(st)} edge="1" parent="1" '
                          f'source="{a}" target="{b}">{g}</mxCell>')
        return i

    @staticmethod
    def _straight(ga, gb, exit, entry):
        """Pick the sides and slide the anchors so a wire between two facing blocks is one straight line whenever the
        blocks overlap across the wire. Anchors given with a fraction other than 0.5 are left as they are."""
        ax, ay, aw, ah = ga
        bx, by, bw, bh = gb
        if exit is None and entry is None:
            if bx >= ax + aw - 2:
                exit, entry = (1, 0.5), (0, 0.5)
            elif bx + bw <= ax + 2:
                exit, entry = (0, 0.5), (1, 0.5)
            elif by >= ay + ah - 2:
                exit, entry = (0.5, 1), (0.5, 0)
            elif by + bh <= ay + 2:
                exit, entry = (0.5, 0), (0.5, 1)
        if not (exit and entry):
            return exit, entry
        e = [float(exit[0]), float(exit[1])]
        n = [float(entry[0]), float(entry[1])]
        if e[0] in (0.0, 1.0) and n[0] in (0.0, 1.0) and e[0] != n[0] and e[1] == 0.5 and n[1] == 0.5:
            lo, hi = max(ay, by), min(ay + ah, by + bh)
            if hi - lo >= 12:
                cb, ca = by + bh / 2.0, ay + ah / 2.0
                y = cb if ay + 6 <= cb <= ay + ah - 6 else (ca if by + 6 <= ca <= by + bh - 6 else (lo + hi) / 2.0)
                return (e[0], round((y - ay) / ah, 4)), (n[0], round((y - by) / bh, 4))
        if e[1] in (0.0, 1.0) and n[1] in (0.0, 1.0) and e[1] != n[1] and e[0] == 0.5 and n[0] == 0.5:
            lo, hi = max(ax, bx), min(ax + aw, bx + bw)
            if hi - lo >= 12:
                cb, ca = bx + bw / 2.0, ax + aw / 2.0
                x = cb if ax + 6 <= cb <= ax + aw - 6 else (ca if bx + 6 <= ca <= bx + bw - 6 else (lo + hi) / 2.0)
                return (round((x - ax) / aw, 4), e[1]), (round((x - bx) / bw, 4), n[1])
        return (e[0], e[1]), (n[0], n[1])

    def xml(self, idx):
        head = (f'<diagram id="p{idx}" name={quoteattr(self.name)}><mxGraphModel dx="1400" dy="800" grid="0" gridSize="10" '
                f'guides="1" tooltips="1" connect="1" arrows="1" fold="1" page="0" pageScale="1" pageWidth="{self.w}" '
                f'pageHeight="{self.h}" background="{self.bg}" math="0" shadow="0"><root><mxCell id="0"/>'
                f'<mxCell id="1" parent="0"/>')
        return head + "".join(self.cells) + "</root></mxGraphModel></diagram>"


def write(pages, path):
    out = '<mxfile host="app.diagrams.net" version="29.6.6">' + "".join(p.xml(i) for i, p in enumerate(pages)) + "</mxfile>\n"
    open(path, "w", encoding="utf-8", newline="").write(out)
