#!/usr/bin/env python3
"""Generate the plain skin: generic host controls only and no images.

Writes TUI Plain.json and TUI - Force Plain.json (the same document for both
layouts) plus the matching native Q-Link maps Q-Links Plain.json and
Q-Links - Force Plain.json. The document uses only the built-in Slider and
Label widgets, one Focus child and one KnobOverlay definition; it names no
image file. Pages cover the core synthesis, effect and voice controls plus a
SKIN page with the theme radios, the status readout, the preset/table/sample
selectors and three pages of modulation amounts, inside the 4 x 4 grid of the
MPC safe area (x <= 1000). The 32 tabs sit on the six function keys as
sub-tabs, so every page is reachable on hardware with six function keys.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
for folder in (ROOT / "tools", ROOT / ".sdk" / "tools"):
    if folder.is_dir() and str(folder) not in sys.path:
        sys.path.insert(0, str(folder))

import gen_ui as g
from skin_json import dumps as compact_json

SKINS = ROOT / "skins"
BACKGROUND = "ff181a23"
TEXT = "ffedf0f7"
MUTED = "ffa0a7b7"
ACCENT = "ffbca3ff"
STATUS = "ff64d9ba"
SLOT_W, SLOT_H = 235, 107
SLOT_X = [24 + col * 247 for col in range(4)]
SLOT_Y = [45, 196, 346, 497]
assert SLOT_X[-1] + SLOT_W == 1000
FUNCTION_KEYS = 6
MAX_TABS = 32
MAX_SUBTABS = 8

params = json.loads((ROOT / "build" / "params.json").read_text(encoding="utf-8"))["params"]
assert any(p["name"] == "Theme Plain" for p in params), "build/params.json has no Theme Plain; build the plugin first"
first = {}
bylower = {}
for p in params:
    first.setdefault(p["name"], p)
    bylower.setdefault(p["name"].lower(), p)


def param(name):
    if name in first:
        return first[name]
    alt = name.replace("_", " ")
    if alt in first:
        return first[alt]
    if alt.lower() in bylower:
        return bylower[alt.lower()]
    raise SystemExit("plain skin: unknown parameter %r" % name)


# The host dump omits very long choice lists and reports the theme switches as
# floats; the pinned engine catalog and the Off/On labels complete them, like
# tools/generate_surface.py does for the custom skins.
catalog_data = json.loads((ROOT / "tools" / "catalog.json").read_text(encoding="utf-8"))
catalog = catalog_data["controls"]
catalog_by_id = {c["id"]: c for c in catalog}
for p in params:
    key = p["name"].replace(" ", "_")
    for title, prefix in [("LFO ", "lfo_1_"), ("Random ", "random_1_"), ("Env ", "env_1_")]:
        if p["name"].startswith(title):
            key = prefix + p["name"][len(title):]
    c = catalog_by_id.get(key)
    if c and c.get("scale") == 0 and c.get("min") == 0 and len(c.get("choices", [])) > 1:
        p["choices"] = c["choices"]
        p["kind"] = "bool" if c["choices"] == ["Off", "On"] else "choice"
    if p["name"] in ("Theme Blue", "Theme Gold", "Theme Plain"):
        p["kind"] = "bool"
        p["choices"] = ["Off", "On"]
    if p["kind"] == "bool" and p.get("choices") != ["Off", "On"]:
        p["choices"] = ["Off", "On"]
    # Run-time selectors list files, tables or presets: never bake names from the
    # build computer into the skin (same rule as generate_surface.py).
    if p["name"].startswith("Library ") or p["name"] == "Preset" or "Table" in p["name"] or (p["kind"] != "bool" and "File" in p["name"]):
        if p.get("choices") != ["Off", "On"]:
            p["choices"] = []
            if p["kind"] != "bool":
                p["kind"] = "float"
    if p["kind"] == "choice" and not p.get("choices"):
        raise SystemExit("plain skin: choice parameter %r has no labels" % p["name"])

SKIP = {
    "beats_per_minute", "polyphony", "effect_chain_order", "view_spectrogram",
    "osc_1_view_2d", "osc_2_view_2d", "osc_3_view_2d",
}
core = [c for c in catalog if not c["id"].startswith("modulation_") and c["id"] not in SKIP]


def selected(prefix):
    return [(c["id"], param(c["id"])["index"]) for c in core if c["id"].startswith(prefix)]


# Ordered pages: a dedicated SKIN page, then the sound modules in signal order.
modules = []
voices = [("Voices", param("Voices")["index"])]
for c in core:
    cid = c["id"]
    if cid.startswith(("osc_", "lfo_", "env_", "random_", "filter_", "fx_", "distortion",
                       "chorus", "flanger", "phaser", "delay", "reverb", "compressor",
                       "eq", "sample_")):
        continue
    voices.append((cid, param(cid)["index"]))
modules.append(("VOICES", voices))
for o in (1, 2, 3):
    modules.append(("OSC%d" % o, selected("osc_%d_" % o)))
modules.append(("SAMPLE", selected("sample_")))
modules.append(("FILT1", selected("filter_1_")))
modules.append(("FILT2", selected("filter_2_")))
modules.append(("FXFLT", selected("filter_fx_")))
for e in range(1, 7):
    modules.append(("ENV%d" % e, selected("env_%d_" % e)))
for l in range(1, 9):
    modules.append(("LFO%d" % l, selected("lfo_%d_" % l)))
for r in range(1, 5):
    modules.append(("RND%d" % r, selected("random_%d_" % r)))
for fx, label in [("distortion", "DIST"), ("chorus", "CHORUS"), ("flanger", "FLANG"),
                  ("phaser", "PHASER"), ("delay", "DELAY"), ("reverb", "REVERB"),
                  ("compressor", "COMP"), ("eq", "EQ")]:
    modules.append((label, selected(fx + "_")))

covered = {cid for _, items in modules for cid, _ in items}
missing = [c["id"] for c in core if c["id"] not in covered]
assert not missing, ("plain skin misses core controls", missing[:10])

flat = []
for label, items in modules:
    flat.extend((label, index) for _, index in items)
indices = [index for _, index in flat]
assert len(indices) == len(set(indices)), "a core parameter appears twice"

SELECTORS = ("Preset", "Preset Category", "Osc 1 Table", "Osc 2 Table", "Osc 3 Table", "Sample File", "LFO File")
DYNAMIC = {"Preset", "Preset Category", "Sample File", "LFO File", "Live Graphics"}
pages = []  # (tabName, [(kind, parameter index), ...])
skin_controls = [("slider", param(name)["index"]) for name in ("Theme Blue", "Theme Gold", "Theme Plain")]
skin_controls.append(("label", param("theme_status")["index"]))
skin_controls.extend(("slider", param(name)["index"]) for name in SELECTORS)
pages.append(("SKIN", skin_controls))
for start in range(0, len(flat), 16):
    chunk = flat[start:start + 16]
    labels = []
    for label, _ in chunk:
        if not labels or labels[-1] != label:
            labels.append(label)
    if len(labels) == 1:
        name = labels[0]
    elif len(labels) == 2 and len(labels[0]) + len(labels[1]) + 1 <= 8:
        name = labels[0] + "/" + labels[1]
    else:
        name = labels[0] + "+"
    assert len(name) <= 8, name
    pages.append((name, [("slider", index) for _, index in chunk]))
# A usable modulation-routing subset: the first 48 route amounts, on their own tabs.
matrix = [("MATRIX", param("modulation_%d_amount" % n)["index"]) for n in range(1, 49)]
for start in range(0, len(matrix), 16):
    chunk = matrix[start:start + 16]
    pages.append(("MATRIX", [("slider", index) for _, index in chunk]))
assert len(pages) <= MAX_TABS, ("too many tabs", len(pages))
per_key = (len(pages) + FUNCTION_KEYS - 1) // FUNCTION_KEYS
assert per_key <= MAX_SUBTABS

style = {"background": BACKGROUND, "accent": ACCENT, "text": TEXT, "muted": MUTED}
slot_bounds = "0 0 %d %d" % (SLOT_W, SLOT_H)


def slider_definition():
    children = [
        g.entry("focus", "Focus", g.focus_data(ACCENT), slot_bounds, "No", "Show", "WhenFocussed"),
        g.entry("slider", "Slider", g.slider_data(), "12 15 %d 77" % (SLOT_W - 24), "No", "Show", "Always"),
    ]
    return g.component_definition(g.control_actions("knob overlay"), children, "00000000")


def page_component(controls):
    children = []
    for slot, (kind, index) in enumerate(controls):
        row, col = divmod(slot, 4)
        bounds = "%d %d %d %d" % (SLOT_X[col], SLOT_Y[row], SLOT_W, SLOT_H)
        p = param_by_index[index]
        handle = "Parameter %d" % index
        if kind == "slider":
            children.append(g.entry(
                "%s %d" % (p["name"], index), "slider", g.obj(("version", 1), ("handleName", "Data")),
                bounds, "Yes", "Hide", "Always", remap=[("Data", handle)]))
        else:
            children.append(g.entry(
                "Theme status", "Label", g.label_data("Value", STATUS, 24.0, "left verticallyCentred"),
                bounds, "No", "Show", "Always", remap=[("Data", handle)]))
    return g.component_definition([], children, BACKGROUND)


def qlink_rects(controls):
    rects = []
    for col in range(4):
        rows = [slot // 4 for slot in range(len(controls)) if slot % 4 == col]
        if not rows:
            continue
        x = SLOT_X[col] - 8
        y = SLOT_Y[min(rows)] - 8
        w = SLOT_W + 16
        h = SLOT_Y[max(rows)] - SLOT_Y[min(rows)] + SLOT_H + 16
        rects.append("%d %d %d %d" % (x, y, w, h))
    return rects


param_by_index = {p["index"]: p for p in params}
tabs = []
maps = []
for page_index, (name, controls) in enumerate(pages):
    fn_key, sub_tab = divmod(page_index, per_key)
    assert fn_key < FUNCTION_KEYS and sub_tab < MAX_SUBTABS
    tabs.append(g.obj(
        ("version", 1), ("tabName", name), ("fnKeyIndex", fn_key), ("fnKeySubIndex", sub_tab),
        ("componentDefinition", page_component(controls)),
        ("qlinkBoundsData", qlink_rects(controls))))
    assigned = {}
    for slot, (kind, index) in enumerate(controls):
        if kind != "slider":
            continue
        row, col = divmod(slot, 4)
        assigned[13 + col - 4 * row] = index
    qmap = g.Obj([("Q-Link %d" % q, assigned.get(q, -1)) for q in range(1, 17)])
    maps.append(g.obj(("Tab", fn_key + 1), ("SubTab", sub_tab + 1), ("Bank Direction", "Column"), ("Q-Links", qmap)))

def dynamic(name):
    return name in DYNAMIC or name.startswith("Library ") or "Table" in name


used_indices = sorted({index for _, controls in pages for _, index in controls})
replacements = [g.obj(("key", "Parameter %d" % index), ("value", list(param_by_index[index]["choices"])))
                for index in used_indices
                if not dynamic(param_by_index[index]["name"])
                and param_by_index[index].get("kind") in ("bool", "choice") and len(param_by_index[index].get("choices", [])) > 1]

tui = g.obj(("pageData", g.obj(
    ("version", 1),
    ("componentDefinitions", g.obj(
        ("version", 2), ("importFiles", []),
        ("localComponentDefinitions", [g.obj(("key", "slider"), ("value", slider_definition())),
                                       g.obj(("key", "knob overlay"), ("value", g.overlay_component("KnobOverlay", g.knob_overlay_data(False), BACKGROUND)))]))),
    ("replacementStrings", replacements),
    ("info", g.obj(("version", 1), ("type", "CompleteDescription"))),
    ("tabs", tabs))))

program_names = ["volume", "filter_1_cutoff", "filter_1_resonance", "filter_2_cutoff", "filter_2_resonance",
                 "osc_1_wave_frame", "osc_1_unison_voices", "env_1_attack", "env_1_decay", "env_1_sustain",
                 "env_1_release", "macro_control_1", "macro_control_2", "macro_control_3", "macro_control_4", "Voices"]
qlinks = g.obj(
    ("version", 4),
    ("info", g.obj(("version", 1), ("type", "CompleteDescription"))),
    ("Screen Mode Q-Links", g.obj(("version", 4), ("map", maps))),
    ("Program Mode Q-Links", g.Obj([("Q-Link %d" % (i + 1), param(n)["index"]) for i, n in enumerate(program_names)])))

tui_text = compact_json(tui) + "\n"
qlinks_text = compact_json(qlinks) + "\n"
assert ".png" not in tui_text and ".png" not in qlinks_text
assert len(tabs) <= MAX_TABS

for name in ("TUI Plain.json", "TUI - Force Plain.json"):
    (SKINS / name).write_text(tui_text, encoding="utf-8")
for name in ("Q-Links Plain.json", "Q-Links - Force Plain.json"):
    (SKINS / name).write_text(qlinks_text, encoding="utf-8")
controls = sum(len(controls) for _, controls in pages)
print("Generated plain skin: %d tabs, %d generic controls, 0 images." % (len(tabs), controls))
