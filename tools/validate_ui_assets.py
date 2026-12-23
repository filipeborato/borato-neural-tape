"""Check source, alpha, legends and compositing against an independent full render."""
from hashlib import sha256
import json
from pathlib import Path
from PIL import Image, ImageChops, ImageStat, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets/generated"
CHECK = ROOT / "validation"


def compare(image, ref, name, limit):
    assert image.size == ref.size
    diff = ImageChops.difference(image.convert("RGB"), ref.convert("RGB"))
    mae = sum(ImageStat.Stat(diff).mean)/3
    print(f"{name} mean absolute error {mae:.4f}/255")
    diff.point(lambda v: min(255, v*5)).save(CHECK / f"{name}-diff.png")
    assert mae < limit, (name, mae)


def validate(standalone=False, cuda=False):
    data = json.loads((OUT/"layout-manifest.json").read_text())
    assert sha256((ROOT/"assets/Borato-NT1-Vector-Master.svg").read_bytes()).hexdigest() == data["sha256"]
    for scale in (1,2):
        suffix = f"@{scale}x.png"
        ref = Image.open(CHECK/("master"+suffix)).convert("RGBA")
        images = {}
        for key, layer in data["layers"].items():
            im = Image.open(OUT/(layer["file"]+suffix)).convert("RGBA")
            x,y,w,h = layer["bounds"]
            assert im.size == (w*scale,h*scale) and im.getbbox(), key
            assert im.getchannel("A").getextrema()[0] == 0, key
            images[key] = (im, (x*scale,y*scale))
        panel = images["panel"][0].copy()

        def paint(key, clip=None):
            im, pos = images[key]
            if clip:
                x,y,w,h,r = [v*scale for v in clip]
                mask = Image.new("L",panel.size)
                ImageDraw.Draw(mask).rounded_rectangle((x,y,x+w-1,y+h-1),r,fill=255)
                im = im.copy()
                region = mask.crop((*pos,pos[0]+im.width,pos[1]+im.height))
                im.putalpha(ImageChops.multiply(im.getchannel("A"),region))
            panel.alpha_composite(im, pos)

        for key, (x,y,w,h) in data["hit"].items():
            for state in ("active","pressed","disabled","inactive"):
                im,(a,b) = images[key+"-"+state]
                for cy in ([0.32,0.67] if key=="power-switch" else [0.5]):
                    box = ((x+w*.18)*scale-a,(y+h*(cy-.17))*scale-b,
                           (x+w*.82)*scale-a,(y+h*(cy+.17))*scale-b)
                    lo,hi = im.crop(box).convert("L").getextrema()
                    assert hi-lo > 65, (key,state,lo,hi)
            active = key in ("cpu-toggle","power-switch","speed-75","quality-std")
            paint(key+("-active" if active else "-inactive"))
        paint("transport-static")
        for side in ("left","right"):
            for part in ("-shadow","-tape","","-shine","-windows","-hub"):
                paint("reel-"+side+"-rotating"+part)
            key = "vu-"+side
            for part in ("-housing","-light","-scale","-needle-shadow","-needle","-glass"):
                paint(key+part, data["clips"][key] if "needle" in part else None)
        for key in images:
            if "-control-" in key:
                paint(key)
        paint("model")
        paint("glass")
        compare(panel,ref,f"layers-{scale}x",0.5)
        if standalone:
            capture = Image.open(CHECK/("standalone"+suffix))
            compare(capture,ref,f"standalone-{scale}x",1.0)
    if standalone:
        resized = Image.open(CHECK/"resized.png")
        assert resized.size == (1050,600)
        moved, off = [Image.open(CHECK/(k+".png")).convert("RGB") for k in ("signal","bypass")]
        for box in [(130,128,468,259),(130,304,468,435),(1312,143,1556,191),(1551,8,1600,77)]:
            assert ImageChops.difference(moved,off).crop(box).getbbox(), box
        start = Image.open(CHECK/"standalone@1x.png").convert("RGB")
        rotated = Image.open(CHECK/"automation.png").convert("RGB")
        change = ImageChops.difference(start, rotated)
        knobs = [v for k,v in data["layers"].items() if k.endswith("-control-rotating")]
        assert len(knobs) == 8
        for layer in knobs:
            x,y,w,h = layer["bounds"]
            assert ImageStat.Stat(change.crop((x,y,x+w,y+h))).mean[0] > 1., layer["file"]
        if cuda:
            gpu = Image.open(CHECK/"gpu.png").convert("RGB")
            for key in ("cpu-toggle","gpu-toggle"):
                x,y,w,h = data["hit"][key]
                box = (x,y,x+w,y+h)
                def light(pic):
                    r,g,b = ImageStat.Stat(pic.crop(box)).mean
                    return r-b
                delta = light(gpu)-light(start)
                assert (delta > 50 if key == "gpu-toggle" else delta < -50), (key, delta)
        idle = Image.open(CHECK/"idle.png").convert("RGB")
        for x in (555,830,1105):
            assert ImageChops.difference(idle,start).crop((x-40,834,x+40,914)).getbbox()
        for y in (259,435):
            assert not ImageChops.difference(moved,off).crop((129,y,469,y+55)).getbbox()
        for box in [(570,120,840,390),(920,120,1190,390),(155,580,302,722)]:
            assert ImageChops.difference(start,moved).crop(box).getbbox(), box
            assert not ImageChops.difference(moved,off).crop(box).getbbox(), box


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--standalone",action="store_true")
    parser.add_argument("--cuda",action="store_true",help="Check the live GPU indicator capture")
    args = parser.parse_args()
    validate(args.standalone or args.cuda, args.cuda)
