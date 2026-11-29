#!/usr/bin/env python3
"""Keep the current blue skin and generate a separately switchable warm gold set."""
import colorsys
import copy
import json
import re
import shutil
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SKINS = ROOT / "skins"
SOURCES = ("TUI.json", "TUI - Force.json")
GOLD_PREFIX = "gold-"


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


def image_refs(node):
    if isinstance(node, dict):
        for value in node.values():
            yield from image_refs(value)
    elif isinstance(node, list):
        for value in node:
            yield from image_refs(value)
    elif isinstance(node, str) and node.endswith(".png"):
        yield node


def transform(node):
    if isinstance(node, dict):
        result = {}
        for key, value in node.items():
            if isinstance(value, str) and ("colour" in key.lower() or "color" in key.lower()) and COLOR_RE.fullmatch(value):
                result[key] = warm_argb(value)
            else:
                result[key] = transform(value)
        return result
    if isinstance(node, list):
        return [transform(value) for value in node]
    if isinstance(node, str) and node.endswith(".png"):
        return GOLD_PREFIX + node
    return node


def make_gold_image(source: Path, destination: Path) -> None:
    rgba = Image.open(source).convert("RGBA")
    rgb = rgba.convert("RGB")
    h, s, v = rgb.convert("HSV").split()
    h = h.point(HUE_LUT)
    lifted = s.point(SAT_LUT)
    bright = v.point(lambda level: 255 if level >= VALUE_MIN else 0)
    s = Image.composite(lifted, s, bright)
    warm = Image.merge("HSV", (h, s, v)).convert("RGB")
    warm.putalpha(rgba.getchannel("A"))
    warm.save(destination)


def main() -> None:
    documents = {}
    blue_sources = {}
    for name in SOURCES:
        stem = "TUI - Force" if name == "TUI - Force.json" else "TUI"
        blue_path = SKINS / f"{stem} Blue.json"
        active_path = SKINS / name
        active = json.loads(active_path.read_text())
        active_is_gold = any(image.startswith(GOLD_PREFIX) for image in image_refs(active))
        source_path = blue_path if active_is_gold and blue_path.is_file() else active_path
        documents[name] = json.loads(source_path.read_text())
        blue_sources[name] = source_path
    refs = sorted({image for document in documents.values() for image in image_refs(document)})
    if any(Path(image).name != image for image in refs):
        raise SystemExit("Skin image references must be file names")

    for image in refs:
        source = SKINS / image
        if not source.is_file():
            raise SystemExit(f"Missing source skin image: {image}")
        make_gold_image(source, SKINS / (GOLD_PREFIX + image))

    for source_name, document in documents.items():
        stem = "TUI - Force" if source_name == "TUI - Force.json" else "TUI"
        blue_path = SKINS / f"{stem} Blue.json"
        if blue_sources[source_name] != blue_path:
            shutil.copyfile(blue_sources[source_name], blue_path)
        gold = transform(copy.deepcopy(document))
        (SKINS / f"{stem} Gold.json").write_text(json.dumps(gold, indent=2) + "\n")

    print(f"Generated blue and gold variants for {len(SOURCES)} layouts; recolored {len(refs)} referenced images.")


if __name__ == "__main__":
    main()
