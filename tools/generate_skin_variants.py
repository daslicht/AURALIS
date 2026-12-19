#!/usr/bin/env python3
"""Keep the current blue skin and generate a separately switchable warm gold set."""
import colorsys
import copy
import json
import re
import sys
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT.parents[1] / "tools"))  # the MPC SDK clone, as generate_surface uses it
import gen_ui as g
from skin_json import dumps as compact_json

SKINS = ROOT / "skins"
SOURCES = ("TUI.json", "TUI - Force.json")
GOLD_PREFIX = "gold-"

# The warm pass lands on these values. Pin them so the selected yellow and the
# dark surfaces stay exact if a blue source changes without changing its role.
GOLD_YELLOW = "ffd556"
GOLD_ACCENT_HUE = 32        # PIL HSV 0..255, about 45 degrees
GOLD_ACCENT_SAT = 169
GOLD_ACCENT_VALUE = 217     # the fader fill's brightness; scaled to 255 below
GOLD_HUE_MIN, GOLD_HUE_MAX = 32, 52
GOLD_SAT_MIN = 140
GOLD_VALUE_MIN = 120
GOLD_HIGHLIGHT_SAT_MIN = 100
GOLD_HIGHLIGHT_VALUE_MIN = 180
GOLD_SOURCES = {"f6e130", "e8e12d", "d9d32b", "ffe63b"}
GOLD_SURFACES = {
    "231e18": "302408",     # panel and control background
    "29231c": "36280a",     # slightly raised surface
    "312a22": "3d2e0c",
    "493f35": "4b3a12",     # scales and slider tracks
}
GOLD_SURFACE_HUE = 30       # #302408 sits at 42 degrees
GOLD_SURFACE_SAT = 180
GOLD_SURFACE_HUE_MIN, GOLD_SURFACE_HUE_MAX = 14, 55
GOLD_SURFACE_SAT_MAX = 140
GOLD_SURFACE_VALUE_MAX = 140


# Accent hues land in a narrow yellow-gold band; the neutral bands keep their
# old targets so text and surfaces come out exactly as before.
SAT_MIN = 48          # below this a colour counts as neutral (text, greys)
SAT_RAMP = 48         # blend the lift in over SAT_MIN..SAT_MIN+SAT_RAMP
SAT_FLOOR = 205       # accents end up at least this saturated
VALUE_MIN = 128       # dark surfaces stay dark and unsaturated


def warm_hue(hue: int) -> int:
    """Map cool accent hues into a saturated yellow-gold band (HSV 0..255)."""
    if hue < 12 or hue >= 242:
        return 10  # copper / warm coral
    if hue < 64:
        return 38  # golden yellow
    if hue < 152:
        return 41  # teal and azure accents -> yellow (blue sits at 145)
    if hue < 170:
        return 22  # amber: neutral blue-greys (157+) and light text
    if hue < 205:
        return 37  # violet accent -> gold
    if hue < 236:
        return 36  # yellow gold
    return 12


def warm_saturation(saturation: int, value: int) -> int:
    """Lift bright chromatic colours, leave greys and dark surfaces untouched."""
    if value < VALUE_MIN or saturation < SAT_MIN:
        return saturation
    blend = min(1.0, (saturation - SAT_MIN) / SAT_RAMP)
    return round(saturation + (max(saturation, SAT_FLOOR) - saturation) * blend)


HUE_LUT = [warm_hue(h) for h in range(256)]
SAT_LUT = [warm_saturation(s, 255) for s in range(256)]
COLOR_RE = re.compile(r"^[0-9a-fA-F]{8}$")


def warm_argb(value: str) -> str:
    alpha, rgb_hex = value[:2], value[2:]
    rgb = Image.new("RGB", (1, 1), "#" + rgb_hex)
    hue, saturation, brightness = rgb.convert("HSV").getpixel((0, 0))
    r, g, b = colorsys.hsv_to_rgb(warm_hue(hue) / 255, warm_saturation(saturation, brightness) / 255, brightness / 255)
    return f"{alpha}{round(r * 255):02x}{round(g * 255):02x}{round(b * 255):02x}"


def load(path: Path):
    # The skins repeat keys on purpose (the KnobOverlay carries two "version"
    # entries), which a plain json round trip would drop, and the colour pass below
    # must not reorder anything. Obj is the SDK's ordered object that keeps both.
    return json.loads(path.read_text(), object_pairs_hook=g.Obj)


def image_refs(node):
    if isinstance(node, g.Obj):
        for _, value in node:
            yield from image_refs(value)
    elif isinstance(node, dict):
        for value in node.values():
            yield from image_refs(value)
    elif isinstance(node, list):
        for value in node:
            yield from image_refs(value)
    elif isinstance(node, str) and node.endswith(".png"):
        yield node


def pin_gold(value: str) -> str:
    alpha, rgb_hex = value[:2], value[2:]
    if rgb_hex in GOLD_SOURCES:
        rgb_hex = GOLD_YELLOW
    else:
        rgb_hex = GOLD_SURFACES.get(rgb_hex, rgb_hex)
    return f"{alpha}{rgb_hex}"


def transform(node):
    if isinstance(node, g.Obj):
        result = []
        for key, value in node:
            if isinstance(value, str) and ("colour" in key.lower() or "color" in key.lower()) and COLOR_RE.fullmatch(value):
                result.append((key, pin_gold(warm_argb(value))))
            else:
                result.append((key, transform(value)))
        return g.Obj(result)
    if isinstance(node, dict):
        return transform(g.Obj(node.items()))
    if isinstance(node, list):
        return [transform(value) for value in node]
    if isinstance(node, str) and node.endswith(".png"):
        return GOLD_PREFIX + node
    return node


def pin_gold_image(image: Image.Image) -> Image.Image:
    """Apply the final yellow and surface palette to an already warm image."""
    image = image.convert("RGBA")
    h, s, v = image.convert("HSV").split()

    # Yellow accents become #ffd556. The mask leaves copper, text and the dark
    # surfaces alone; scaling the fader fill's value to 255 keeps the shading.
    hue_mask = h.point(lambda level: 255 if GOLD_HUE_MIN <= level <= GOLD_HUE_MAX else 0)
    sat_mask = s.point(lambda level: 255 if level >= GOLD_SAT_MIN else 0)
    value_mask = v.point(lambda level: 255 if level >= GOLD_VALUE_MIN else 0)
    accent = ImageChops.multiply(ImageChops.multiply(hue_mask, sat_mask), value_mask)
    h = Image.composite(Image.new("L", image.size, GOLD_ACCENT_HUE), h, accent)
    s = Image.composite(Image.new("L", image.size, GOLD_ACCENT_SAT), s, accent)
    bright = v.point(lambda level: min(255, round(level * 255 / GOLD_ACCENT_VALUE)))
    v = Image.composite(bright, v, accent)

    # Pale specular highlights sit below the accent saturation threshold but
    # are still yellow. Pull only their hue into the band; keep them pale.
    highlight_hue = h.point(lambda level: 255 if GOLD_HUE_MIN <= level <= GOLD_HUE_MAX else 0)
    highlight_sat = s.point(lambda level: 255 if GOLD_HIGHLIGHT_SAT_MIN <= level < GOLD_SAT_MIN else 0)
    highlight_value = v.point(lambda level: 255 if level >= GOLD_HIGHLIGHT_VALUE_MIN else 0)
    highlight = ImageChops.multiply(ImageChops.multiply(highlight_hue, highlight_sat), highlight_value)
    h = Image.composite(Image.new("L", image.size, GOLD_ACCENT_HUE), h, highlight)

    # Dark surfaces get the #302408 hue. Their brightness stays, so bevels,
    # shadows and gradients survive; the exact JSON backgrounds sit above 140
    # brightness and are not touched here.
    surface_hue = h.point(lambda level: 255 if GOLD_SURFACE_HUE_MIN <= level <= GOLD_SURFACE_HUE_MAX else 0)
    surface_sat = s.point(lambda level: 255 if level <= GOLD_SURFACE_SAT_MAX else 0)
    surface_value = v.point(lambda level: 255 if level < GOLD_SURFACE_VALUE_MAX else 0)
    surface = ImageChops.multiply(ImageChops.multiply(surface_hue, surface_sat), surface_value)
    h = Image.composite(Image.new("L", image.size, GOLD_SURFACE_HUE), h, surface)
    s = Image.composite(Image.new("L", image.size, GOLD_SURFACE_SAT), s, surface)

    result = Image.merge("HSV", (h, s, v)).convert("RGB")
    result.putalpha(image.getchannel("A"))
    return result


def make_gold_image(source: Path, destination: Path) -> None:
    rgba = Image.open(source).convert("RGBA")
    h, s, v = rgba.convert("HSV").split()
    h = h.point(HUE_LUT)
    lifted = s.point(SAT_LUT)
    bright = v.point(lambda level: 255 if level >= VALUE_MIN else 0)
    s = Image.composite(lifted, s, bright)
    warm = Image.merge("HSV", (h, s, v)).convert("RGBA")
    warm.putalpha(rgba.getchannel("A"))
    pin_gold_image(warm).save(destination)


def main() -> None:
    documents = {}
    for name in SOURCES:
        stem = "TUI - Force" if name == "TUI - Force.json" else "TUI"
        blue_path = SKINS / f"{stem} Blue.json"
        active_path = SKINS / name
        active = load(active_path)
        refs = list(image_refs(active))
        active_is_gold = any(image.startswith(GOLD_PREFIX) for image in refs)
        # A plain active skin names no images; the blue variant stays the source then.
        active_is_plain = not refs and not active_is_gold
        source_path = blue_path if (active_is_gold or active_is_plain) and blue_path.is_file() else active_path
        documents[name] = load(source_path)
    refs = sorted({image for document in documents.values() for image in image_refs(document)})
    if any(Path(image).name != image for image in refs):
        raise SystemExit("Skin image references must be file names")
    # A few gold images are named at run time rather than in a document. Rebuild
    # the ones whose blue source still exists, so no old palette survives there.
    refs = sorted(set(refs) | {
        path.name[len(GOLD_PREFIX):]
        for path in SKINS.glob(GOLD_PREFIX + "*.png")
        if (SKINS / path.name[len(GOLD_PREFIX):]).is_file()
    })

    for image in refs:
        source = SKINS / image
        if not source.is_file():
            raise SystemExit(f"Missing source skin image: {image}")
        make_gold_image(source, SKINS / (GOLD_PREFIX + image))


    for source_name, document in documents.items():
        stem = "TUI - Force" if source_name == "TUI - Force.json" else "TUI"
        # User request (0.0.47): all variants are written minified, like the active
        # files from generate_surface.py. The device reads standard JSON; the values
        # are the same, only the indentation is gone. With a gold active skin the
        # blue files hold the clean source the gold is derived from, so rewriting
        # them is idempotent.
        (SKINS / f"{stem} Blue.json").write_text(compact_json(documents[source_name]) + "\n")
        gold = transform(copy.deepcopy(document))
        (SKINS / f"{stem} Gold.json").write_text(compact_json(gold) + "\n")

    print(f"Generated blue and gold variants for {len(SOURCES)} layouts; recolored {len(refs)} referenced images.")


if __name__ == "__main__":
    main()
