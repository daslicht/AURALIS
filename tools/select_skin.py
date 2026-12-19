#!/usr/bin/env python3
"""Select the blue, gold or plain MPC/Force skin before building and deploying."""
import argparse
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKINS = ROOT / "skins"

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("theme", choices=("blue", "gold", "plain"))
theme = parser.parse_args().theme.title()

# Blue and Gold share the custom skin's Q-Link maps; the plain skin has its own.
qlinks = "Q-Links Plain" if theme == "Plain" else "Q-Links Blue"
pairs = ((f"TUI {theme}.json", "TUI.json"),
         (f"TUI - Force {theme}.json", "TUI - Force.json"),
         (f"{qlinks}.json", "Q-Links.json"),
         (f"Q-Links - Force {qlinks[8:]}.json", "Q-Links - Force.json"))
for variant, active in pairs:
    source = SKINS / variant
    if not source.is_file():
        raise SystemExit(f"Missing {source.name}; run the skin generators first")
    shutil.copyfile(source, SKINS / active)

print(f"Selected {theme} skin. Build and deploy to apply it to the device.")
