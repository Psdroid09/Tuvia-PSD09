"""Build the LiveArea files from full-size (840x500) design layers.

Each button or logo layer is drawn on its own transparent 840x500 canvas, so
its position on the card is wherever the artist put it. This crops every layer
to its visible pixels, converts all images to 256-color palette PNGs (the
LiveArea only accepts indexed PNGs), and writes template.xml with each image
offset inside its frame so it lands exactly where it was drawn.

It also converts the 960x544 picture shown behind the app while it starts
(sce_sys/pic0.png) to the same indexed format.

Usage: python tools/livearea_assets.py <layer folder> <sce_sys/livearea/contents>
       python tools/livearea_assets.py pic0 <960x544 png> <sce_sys/pic0.png>
"""
import sys
from pathlib import Path
from PIL import Image

CARD_W, CARD_H = 840, 500
STYLE = 'a3'
# Native a3 slots as (centre x, centre y, width, height), relative to the card
# centre with +y up (the RCO convention used by template.xml offsets).
SLOTS = {1: (-290, 64, 260, 200), 2: (290, 64, 260, 200),
         3: (-290, -141, 260, 210), 4: (0, -141, 320, 210), 5: (290, -141, 260, 210)}
# frame id -> (layer file, launch parameter or None)
FRAMES = {1: ('bg1.png', 'shorts'), 2: ('bg2.png', 'search'), 3: ('bg3.png', 'subscriptions'),
          4: ('bglogo.png', None), 5: ('bg4.png', 'account')}


def palette(image):
    """256-color palette PNG, keeping partial alpha in the palette's tRNS."""
    return image.quantize(colors=256, method=Image.Quantize.LIBIMAGEQUANT)


def main(src, out):
    out.mkdir(parents=True, exist_ok=True)
    bg = Image.open(src / 'bg0 1.png').convert('RGB')
    assert bg.size == (CARD_W, CARD_H), bg.size
    palette(bg).save(out / 'bg0.png', optimize=True)
    gate = Image.open(src / 'startup.png').convert('RGB')
    assert gate.size == (280, 158), gate.size
    palette(gate).save(out / 'startup.png', optimize=True)

    frames = []
    for frame, (name, param) in FRAMES.items():
        layer = Image.open(src / name).convert('RGBA')
        assert layer.size == (CARD_W, CARD_H), (name, layer.size)
        left, top, right, bottom = layer.getchannel('A').getbbox()
        w, h = right - left, bottom - top
        palette(layer.crop((left, top, right, bottom))).save(out / ('frame%d.png' % frame), optimize=True)
        cx, cy, sw, sh = SLOTS[frame]
        # The image centre relative to its slot centre, +y up.
        x = (left + w // 2 - CARD_W // 2) - cx
        y = (CARD_H // 2 - top - h // 2) - cy
        inside = abs(x) * 2 + w <= sw and abs(y) * 2 + h <= sh
        print('frame%d %-11s %3dx%-3d at x=%4d y=%4d %s' % (
            frame, name, w, h, x, y, '' if inside else '(extends past its slot)'))
        target = '\n      <target>psla:%s</target>' % param if param else ''
        frames.append('''  <frame id="frame%d">
    <liveitem default="on">
      <image align="center" valign="center" origin="frame" width="%d" height="%d" x="%d" y="%d">frame%d.png</image>%s
    </liveitem>
  </frame>''' % (frame, w, h, x, y, frame, target))

    xml = '''<?xml version="1.0" encoding="utf-8"?>
<livearea style="%s" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg0.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
%s
</livearea>
''' % (STYLE, '\n'.join(frames))
    (out / 'template.xml').write_bytes(xml.encode('utf8'))
    for path in sorted(out.glob('*.png')):
        print('%-12s %6d bytes' % (path.name, path.stat().st_size))


def pic0(src, out):
    image = Image.open(src).convert('RGB')
    assert image.size == (960, 544), image.size
    palette(image).save(out, optimize=True)
    print('%-12s %6d bytes' % (out.name, out.stat().st_size))


if __name__ == '__main__':
    if sys.argv[1] == 'pic0':
        pic0(Path(sys.argv[2]), Path(sys.argv[3]))
    else:
        main(Path(sys.argv[1]), Path(sys.argv[2]))
