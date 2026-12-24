"""Split the official NT-1 drawing, retaining SVG ancestors, definitions and paint order."""
from copy import deepcopy
from hashlib import sha256
from io import BytesIO
import json
import math
from pathlib import Path
import re
import xml.etree.ElementTree as ET

from PIL import Image, ImageEnhance
import resvg_py

ROOT = Path(__file__).resolve().parents[1]
MASTER = ROOT / "assets/Borato-NT1-Vector-Master.svg"
OUT = ROOT / "assets/generated"
CHECK = ROOT / "validation"
KNOBS = "input drive bias mix output wow flutter hiss".split()
BUTTONS = "cpu-toggle gpu-toggle power-switch speed-375 speed-75 quality-std quality-hq preset-prev preset-next preset-save".split()
SIDES = ("left", "right")
ET.register_namespace("", "http://www.w3.org/2000/svg")


def transform(node):
    match = re.fullmatch(r"translate\(([-.\d]+) ([-.\d]+)\)(?: rotate\(([-.\d]+)\))?", node.get("transform", ""))
    if not match:
        raise ValueError(node.attrib)
    return tuple(float(v or 0) for v in match.groups())


def generate():
    svg = ET.parse(MASTER).getroot()
    assert svg.get("viewBox") == "0 0 1659 948"
    ids = {e.get("id"): e for e in svg.iter() if e.get("id")}
    assert len(ids) == len(svg.findall(".//*[@id]"))
    for name in ["chassis-static", "brushed-metal-texture", "header-static", "transport-static",
                 "model-panel-static", "model-led-display", "preset-bezel", *BUTTONS]:
        assert ids[name].tag.endswith("}g"), name
    parents = {c: p for p in svg.iter() for c in p}
    defs = svg.find("{http://www.w3.org/2000/svg}defs")
    assert defs is not None
    assert parents[ids["brushed-metal-texture"]] is ids["chassis-static"]
    assert parents[ids["model-led-display"]] is ids["model-panel-static"]
    data = dict(viewBox=[0, 0, 1659, 948], sha256=sha256(MASTER.read_bytes()).hexdigest(),
                layers={}, clips={}, ticks=[], hit={}, densities=[1, 2])
    CHECK.mkdir(exist_ok=True)

    def export(folder, key, nodes, pivot=None, angle=0, brightness=1):
        # Retain complete selected branches and the path to each branch.
        keep = set(nodes)
        for node in nodes:
            while node in parents:
                node = parents[node]
                keep.add(node)
        hidden = [c for p in keep.difference(nodes) for c in p if c not in keep and c is not defs]
        for e in hidden:
            assert "display" not in e.attrib
            e.set("display", "none")
        xml = ET.tostring(svg, encoding="unicode")
        for e in hidden:
            del e.attrib["display"]
        path = OUT / folder / key
        path.parent.mkdir(exist_ok=True, parents=True)
        frames = []
        for s in data["densities"]:
            has_text = any(e.tag.endswith("}text") for n in nodes for e in n.iter())
            png = resvg_py.svg_to_bytes(svg_string=xml, zoom=s, skip_system_fonts=not has_text)
            frames.append(Image.open(BytesIO(png)).convert("RGBA"))
        boxes = [im.getbbox() for im in frames]
        assert all(boxes), key
        normal, high = boxes
        box = [min(a, b//2) if i < 2 else max(a, (b+1)//2)
               for i, (a, b) in enumerate(zip(normal, high))]
        for s, im in enumerate(frames, 1):
            im = im.crop(tuple(v*s for v in box))
            if brightness != 1:
                im = ImageEnhance.Brightness(im).enhance(brightness)
            im.save(f"{path}@{s}x.png")
        x, y, x2, y2 = box
        data["layers"][key] = dict(file=f"{folder}/{key}", bounds=[x, y, x2-x, y2-y],
                                   pivot=pivot, angle=angle)
        print(key, box, flush=True)

    for s in data["densities"]:
        (CHECK / f"master@{s}x.png").write_bytes(resvg_py.svg_to_bytes(svg_path=str(MASTER), zoom=s))

    display = ids["model-led-display"]
    window = display[-1]
    assert [len(e) for e in window] == [0, 392, 111, 111, 222, 0, 0]
    static = [ids[k] for k in ["chassis-static", "header-static", "preset-bezel", "cpu-gpu-bezel"]]
    export("reels", "transport-static", [ids["transport-static"]])
    static += [e for e in ids["model-panel-static"] if e != display] + display[:4] + window[:2]
    centres = [(228,650), (529,650), (830,650), (1131,650), (1432,650), (555,874), (830,874), (1105,874)]
    for name, centre in zip(KNOBS, centres):
        key = name + "-control"
        control = ids[key]
        assert list(control) == [ids[key+"-"+part] for part in ("static-scale","shadow","rotating","specular-overlay")]
        assert parents[control] is svg and transform(control) == (*centre, 0)
        assert control[2].get("transform") == "rotate(0)"
        for e in control:
            export("knobs", e.get("id"), [e], centre)
    export("backgrounds", "panel", static)
    export("displays", "model", window[2:5])
    export("displays", "glass", window[5:])
    dots = window[2]
    data["led"] = [float(dots[0].get("cx")), float(dots[0].get("cy")),
                   (float(dots[1].get("cx"))-float(dots[0].get("cx")))/4,
                   round(float(dots[2].get("cy"))-float(dots[0].get("cy")), 2)]

    for side, x in zip(SIDES, (704,1056)):
        key = f"reel-{side}-rotating"
        reel = ids[key]
        shadow = ids[key+"-shadow"]
        assert parents[reel] is parents[shadow] is svg
        assert transform(shadow) == (x,254,0)
        cx, cy, angle = transform(reel)
        assert (cx,cy) == (x,254)
        assert len(reel) == 8 and reel[3].get("transform") == reel[7].get("transform") == f"rotate({-angle})"
        assert "mask" in reel[1].attrib and "clip-path" in reel[0].attrib
        for part, elements in [("-shadow",[shadow]), ("-tape",reel[:1]), ("",reel[1:3]),
                               ("-shine",reel[3:4]), ("-windows",reel[4:7]), ("-hub",reel[7:])]:
            export("reels", key+part, elements, (cx,cy), angle if part in ("-tape","","-windows") else 0)

        key = "vu-"+side
        vu = ids[key]
        vx, vy, rot = transform(vu)
        assert parents[vu] is svg and rot == 0 and vu[0] == ids[key+"-housing"]
        card, front = vu[0][-1], vu[1]
        clip = "clip-"+key+"-card"
        assert card.get("clip-path") == front.get("clip-path") == f"url(#{clip})"
        rect = ids[clip][0]
        a,b,w,h,r = (float(rect.get(k)) for k in ("x","y","width","height","rx"))
        data["clips"][key] = [vx+a,vy+b,w,h,r]
        export("meters", key+"-housing", vu[0][:-1]+vu[2:])
        export("meters", key+"-light", card[:3])
        export("meters", key+"-scale", card[3:])
        export("meters", key+"-glass", front[2:])
        # Defer the original clip until after JUCE rotates the entire pointer.
        clip_url = front.attrib.pop("clip-path")
        for child, suffix in zip(front[:2], ("-needle-shadow","-needle")):
            assert child == ids[key+suffix]
            px,py,angle = transform(child)
            export("meters", key+suffix, [child], (vx+px,vy+py), angle)
        front.set("clip-path", clip_url)
        ticks = [[int(label.text), math.degrees(math.atan2(float(line.get("x1"))-px, py-float(line.get("y1"))))]
                 for line,label in zip(card[5:23:2],card[6:23:2])]
        assert not data["ticks"] or ticks == data["ticks"]
        data["ticks"] = ticks

    for key in BUTTONS:
        button = ids[key]
        x,y,_ = transform(button)
        cpu = key.endswith("toggle")
        power = key == "power-switch"
        preset_btn = key.startswith("preset-")
        if cpu:
            data["hit"][key] = [x+3, y+3, 77, 36]
        elif power:
            data["hit"][key] = [x, y, 49, 69]
        elif preset_btn:
            w = 77 if key == "preset-save" else 38
            data["hit"][key] = [x+1, y+3, w, 35]
        else:
            data["hit"][key] = [x, y, 102, 47]
        for state in ("active","inactive","pressed","disabled"):
            active = state in ("active","pressed")
            brightness = {"pressed":0.79,"disabled":0.81}.get(state,1)
            original = list(button)
            original_transform = button.get("transform")
            if power:
                button[:] = deepcopy(original)
                if not active:
                    for e in button[5:11]:
                        e.set("opacity","0.3")
            elif preset_btn:
                button[:] = deepcopy(original)
                if active:
                    swap = {
                        "url(#keycap-silver-rim)": "url(#keycap-orange-rim)",
                        "url(#keycap-silver-face)": "url(#keycap-orange-face)",
                        "#585046": "#561904",
                        "#cec4b6": "#d45418",
                        "#857b70": "#882b06",
                        "#f4eee5": "#f69e63",
                        "#131211": "#fff9ee",
                    }
                    for elem in button:
                        for attr in ("fill", "stroke"):
                            val = elem.get(attr)
                            if val in swap:
                                elem.set(attr, swap[val])
                    button[-1].set("filter", "url(#txt-glow-warm)")
            else:
                # Use the original matching keycap including its lighting and type.
                source = ("cpu-toggle" if active else "gpu-toggle") if cpu else ("speed-75" if active else "speed-375")
                cap = deepcopy(ids[source])
                cap[-1].text = button[-1].text
                dx = float(button[-1].get("x")) - float(cap[-1].get("x"))
                button[:] = cap[:]
                if dx:
                    button.set("transform", f"translate({x+dx} {y})")
            export("buttons",key+"-"+state,[button],brightness=brightness)
            button[:] = original
            button.set("transform", original_transform)
    (OUT / "layout-manifest.json").write_text(json.dumps(data, indent=2)+"\n", encoding="utf8")


if __name__ == "__main__":
    generate()
    from validate_ui_assets import validate
    validate()
