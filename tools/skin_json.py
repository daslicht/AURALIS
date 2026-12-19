#!/usr/bin/env python3
"""Write the MPC skin JSON without whitespace.

The SDK dumper (gen_ui.dump_json) steps four spaces per level, which made the
TUI files 4.7 to 9.2 MiB although their values fit in 2.1 to 2.7 MiB. The host
parses standard JSON, so the same values, in the same order, can be stored
without any spaces. gen_ui.Obj keeps repeated keys (the KnobOverlay has two
"version" keys); this writer keeps them too.
"""
import json

import gen_ui as g


def dumps(value) -> str:
    """Compact JSON for plain values, lists, dicts and gen_ui.Obj."""
    if isinstance(value, g.Obj):
        return "{" + ",".join(json.dumps(str(key)) + ":" + dumps(item) for key, item in value) + "}"
    if isinstance(value, dict):
        return "{" + ",".join(json.dumps(str(key)) + ":" + dumps(item) for key, item in value.items()) + "}"
    if isinstance(value, (list, tuple)):
        return "[" + ",".join(dumps(item) for item in value) + "]"
    if isinstance(value, bool):
        return "true" if value else "false"
    if value is None:
        return "null"
    if isinstance(value, int):
        return str(value)
    if isinstance(value, float):
        return repr(value)
    return json.dumps(value, ensure_ascii=False)
