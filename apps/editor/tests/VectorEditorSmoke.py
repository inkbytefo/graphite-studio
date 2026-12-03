"""Native X11 smoke for vector object/anchor edits and SVG export.
Usage: python3 VectorEditorSmoke.py GraphiteStudio Ay-Kapisi.gsp output-dir
Requires a fresh 1440x900 X11 display, xdotool and Pillow XCB.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import time
from PIL import Image, ImageChops, ImageGrab

binary, project, out = (Path(x).resolve() for x in sys.argv[1:])
out.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, XDG_CONFIG_HOME=str(out/"config"), XDG_CACHE_HOME=str(out/"cache"))
p = subprocess.Popen([binary, project], env=env)

def xd(*args):
    subprocess.run(["xdotool",*map(str,args)],check=True)
def key(chord, wait=.35):
    xd("key","--delay",135,chord)
    time.sleep(wait)
def click(x,y):
    xd("mousemove",int(x),int(y),"mousedown",1,"sleep",".13","mouseup",1)
    time.sleep(.30)
def drag(a,b):
    xd("mousemove",*map(round,a),"mousedown",1,"sleep",".14","mousemove",*map(round,b),"sleep",".27","mouseup",1)
    time.sleep(.4)
def screen():
    return ImageGrab.grab().convert("RGB")
def file_dialog(path):
    key("ctrl+a",.1)
    xd("type","--delay",3,str(path))
    key("Return",.7)
    for _ in range(15):
        if path.is_file() and path.stat().st_size: return
        time.sleep(.25)
    raise AssertionError(f"No output: {path}")
def command(name):
    key("ctrl+k")
    xd("type","--delay",4,name)
    key("Return",.65)

try:
    window = subprocess.check_output(["timeout","20","xdotool","search","--sync","--onlyvisible","--pid",
        str(p.pid),"--name","^Graphite Studio$"],text=True).splitlines()[0]
    xd("windowfocus",window)
    xd("mousemove",1000,100)
    time.sleep(3.5)
    initial = screen()
    initial.save(out/"Ay-Kapisi-Graphite.png")
    canvas = initial.crop((70,100,1110,850))
    mask = Image.new("L",canvas.size)
    mask.putdata([255 if px == (19,35,49) else 0 for px in canvas.getdata()])
    a,b,c,d=mask.getbbox()
    x0,y0,x1,y1=a+70,b+100,c+70,d+100
    assert abs((x1-x0)/(y1-y0)-480/360)<.025
    def pt(x,y):
        return round(x0+x*(x1-x0)/480), round(y0+y*(y1-y0)/360)
    key("a")
    # Select Nodes from the Vector tool selector (default 100% UI scale).
    click(159,46)
    menu=screen()
    menu.save(out/"Vector-Tools.png")
    click(119,121)
    click(*pt(240,45))
    drag(pt(240,36),pt(222,24))
    xd("mousemove",1068,110)
    screen().save(out/"Ay-Kapisi-Dugumler.png")
    command("Export active vector layer as SVG")
    changed = out/"desktop-edited.svg"
    changed.unlink(missing_ok=True)
    file_dialog(changed)
    anchor=re.search(r'M([\d.]+) ([\d.]+)C',changed.read_text())
    assert anchor and abs(float(anchor[1])-222)<1 and abs(float(anchor[2])-24)<1, changed.read_text()
    key("ctrl+z")
    command("Export active vector layer as SVG")
    reverted=out/"desktop-reverted.svg"
    reverted.unlink(missing_ok=True)
    file_dialog(reverted)
    assert 'M240 36' in reverted.read_text(), reverted.read_text()
    # Pen workflow: reset mode, click two corners and drag one Bézier handle.
    click(159,46)
    click(119,68)
    click(*pt(163,297))
    drag(pt(240,308),pt(257,303))
    click(*pt(319,297))
    key("Return")
    command("Export active vector layer as SVG")
    pen=out/"desktop-pen.svg"
    pen.unlink(missing_ok=True)
    file_dialog(pen)
    assert pen.read_text().count("<path ")==7 and "C" in pen.read_text().split("<path ")[-1]
    screen().save(out/"Vector-Pen-Graphite.png")
    key("ctrl+z")
    key("ctrl+q")
    assert p.wait(timeout=10)==0
    print("Native editor: node drag, undo, Pen curve and SVG exports passed.")
finally:
    if p.poll() is None:
        p.terminate();p.wait(timeout=10)
