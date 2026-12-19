#!/usr/bin/env python3
"""Guard the shipped skin JSON: minified, self-contained, no dead values.

The eight TUI documents and the Q-Link maps are written minified by
tools/skin_json.py (same values, key order and repeated keys as the SDK dumper),
and tools/generate_surface.py leaves out every definition and replacementStrings
entry no page can reach. This check keeps both promises on the shipped files:
the text is exactly the canonical minified form, every custom component a page
names has a definition, every definition is reachable from the tabs, and every
replacementStrings entry belongs to a parameter the pages use.

    python tools/check_skin_json.py

Needs gen_ui on PYTHONPATH (PYTHONPATH=tools:.sdk/tools), as the generators do.
"""
import json
import re
from pathlib import Path

from gen_ui import Obj
from skin_json import dumps

ROOT = Path(__file__).resolve().parents[1]
SKINS = ROOT / "skins"
DOCUMENTS = ("TUI.json", "TUI Gold.json", "TUI Blue.json", "TUI Plain.json",
             "TUI - Force.json", "TUI - Force Gold.json", "TUI - Force Blue.json", "TUI - Force Plain.json")
QLINKS = ("Q-Links.json", "Q-Links - Force.json",
          "Q-Links Blue.json", "Q-Links - Force Blue.json",
          "Q-Links Plain.json", "Q-Links - Force Plain.json")
BUILTIN = {"Label", "Image", "Button", "Knob", "Slider", "Envelope", "Focus", "KnobOverlay", "Plotter"}


def get(node, key):
    """Read one key from an Obj (ordered pairs, duplicates kept) or a dict."""
    if isinstance(node, Obj):
        for k, v in node:
            if k == key:
                return v
        raise KeyError(key)
    return node[key]


def strings(node):
    if isinstance(node, Obj):
        for _, value in node:
            yield from strings(value)
    elif isinstance(node, dict):
        for value in node.values():
            yield from strings(value)
    elif isinstance(node, (list, tuple)):
        for value in node:
            yield from strings(value)
    elif isinstance(node, str):
        yield node


def custom_types(node, out):
    if isinstance(node, Obj):
        data = None
        for key, value in node:
            if key == "componentData":
                data = value
        if isinstance(data, Obj):
            out.add(get(data, "type"))
        for _, value in node:
            custom_types(value, out)
    elif isinstance(node, dict):
        data = node.get("componentData")
        if isinstance(data, dict):
            out.add(data.get("type"))
        for value in node.values():
            custom_types(value, out)
    elif isinstance(node, (list, tuple)):
        for value in node:
            custom_types(value, out)


def check_document(path):
    raw = path.read_text(encoding="utf-8")
    doc = json.loads(raw, object_pairs_hook=Obj)
    if raw != dumps(doc) + "\n":
        return [f"{path.name}: not in canonical minified form"]
    errors = []
    page = get(doc, "pageData")
    entries = get(get(page, "componentDefinitions"), "localComponentDefinitions")
    tabs = get(page, "tabs")
    values = {get(entry, "key"): get(entry, "value") for entry in entries}
    keys = set(values)
    reached = set()
    pending = list(set(strings(tabs)) & keys)
    while pending:
        key = pending.pop()
        if key in reached:
            continue
        reached.add(key)
        pending.extend((set(strings(values[key])) & keys) - reached)
    dead = sorted(keys - reached)
    if dead:
        errors.append(f"{path.name}: unreachable definitions: {dead[:5]}")
    types = set()
    custom_types(tabs, types)
    for value in values.values():
        custom_types(value, types)
    missing = sorted(t for t in types if t and t not in BUILTIN and t not in values)
    if missing:
        errors.append(f"{path.name}: component types without a definition: {missing[:5]}")
    used = {int(m.group(1)) for text in strings([tabs, entries]) for m in re.finditer(r"Parameter (\d+)", text)}
    dead_labels = [get(row, "key") for row in get(page, "replacementStrings") if int(get(row, "key").split()[-1]) not in used]
    if dead_labels:
        errors.append(f"{path.name}: replacementStrings for unused parameters: {dead_labels[:5]}")
    return errors


def main():
    errors = []
    for name in DOCUMENTS:
        path = SKINS / name
        if not path.is_file():
            errors.append(f"{name}: missing (run the skin generators)")
            continue
        errors.extend(check_document(path))
    for name in QLINKS:
        path = SKINS / name
        if not path.is_file():
            errors.append(f"{name}: missing")
            continue
        raw = path.read_text(encoding="utf-8")
        if raw != dumps(json.loads(raw, object_pairs_hook=Obj)) + "\n":
            errors.append(f"{name}: not in canonical minified form")
    if errors:
        for error in errors:
            print("FAIL:", error)
        return 1
    print(f"PASS: {len(DOCUMENTS)} TUI documents and {len(QLINKS)} Q-Link maps are minified, every definition and choice list is reachable")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
