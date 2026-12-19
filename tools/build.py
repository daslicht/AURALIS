#!/usr/bin/env python3
"""Build Auralis with the current version on the HOME tab.

Every run increments the last number of the version in plugin.json (0.0.43 ->
0.0.44), regenerates all six skins so the AURALIS label on HOME and the other
version lines carry the new number, runs the skin checks and then calls the SDK
build. plugin.json stays the single source for version.xml and the manifest.

Usage: python3 tools/build.py [.] [SDK build options, e.g. --desktop]
"""
import importlib.util
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def find_sdk():
    """The SDK folder: the local snapshot, or two levels above inside a checkout."""
    local = ROOT / ".sdk"
    if (local / "tools" / "build.py").is_file():
        return local
    parent = ROOT.parents[1] if len(ROOT.parents) > 1 else None
    if parent is not None and (parent / "tools" / "build.py").is_file() and (parent / "framework").is_dir():
        return parent
    return local


def tools_python():
    """The interpreter with Pillow, for the skin generator and the skin checks."""
    candidates = [os.environ.get("AURALIS_PYTHON"), "/usr/local/bin/python3", sys.executable, shutil.which("python3")]
    for candidate in candidates:
        if not candidate or not Path(candidate).is_file():
            continue
        probe = subprocess.run([candidate, "-c", "import PIL"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if probe.returncode == 0:
            return candidate
    raise SystemExit("No Python with Pillow found; set AURALIS_PYTHON to a Python that has Pillow.")


def sdk_options(sdk_build, args):
    """Let the SDK parser check the forwarded options before the version is bumped.

    --help prints the SDK help and exits 0; a bad option exits 2. Both leave
    plugin.json untouched. If the SDK script cannot be loaded, only help is
    handled here and the SDK build reports the rest itself.
    """
    try:
        spec = importlib.util.spec_from_file_location("_auralis_sdk_build", str(sdk_build))
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        parse_args = module.parse_args
    except Exception:
        if any(a in ("-h", "--help") for a in args):
            raise SystemExit(subprocess.run([sys.executable, str(sdk_build), "--help"]).returncode)
        return
    try:
        parse_args([str(ROOT), *args])
    except SystemExit as stop:
        raise SystemExit(stop.code)


def run(argv, env):
    print("+", " ".join(str(a) for a in argv), flush=True)
    code = subprocess.run([str(a) for a in argv], cwd=str(ROOT), env=env).returncode
    if code:
        raise SystemExit(code)


def bump_version():
    path = ROOT / "plugin.json"
    manifest = json.loads(path.read_text(encoding="utf-8"))
    old = str(manifest.get("version", "0.0.0"))
    parts = old.split(".")
    try:
        parts[-1] = str(int(parts[-1]) + 1)
    except ValueError:
        parts.append("1")
    new = ".".join(parts)
    manifest["version"] = new
    path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print("Version %s -> %s" % (old, new), flush=True)
    return new


def active_theme():
    """The skin currently active in skins/, so a build keeps the selected theme."""
    active = ROOT / "skins" / "TUI.json"
    try:
        if active.is_file():
            data = active.read_bytes()
            for theme in ("gold", "blue", "plain"):
                variant = ROOT / "skins" / ("TUI %s.json" % theme.title())
                if variant.is_file() and variant.read_bytes() == data:
                    return theme
    except OSError:
        pass
    try:
        theme = json.loads((ROOT / "Skin.json").read_text(encoding="utf-8")).get("theme", "")
        if theme in ("blue", "gold", "plain"):
            return theme
    except (OSError, ValueError):
        pass
    return "gold"


def main():
    sdk = find_sdk()
    sdk_build = sdk / "tools" / "build.py"
    if not sdk_build.is_file():
        raise SystemExit("SDK build script not found: %s" % sdk_build)
    args = sys.argv[1:]
    # Accept the SDK call style with the project path as the first argument.
    if args and not args[0].startswith("-"):
        candidate = Path(args[0])
        if candidate.exists() and candidate.resolve() == ROOT:
            args = args[1:]
    sdk_options(sdk_build, args)
    tools = tools_python()
    bump_version()
    env = dict(os.environ)
    env["PYTHONPATH"] = os.pathsep.join(p for p in [str(ROOT / "tools"), str(sdk / "tools"), env.get("PYTHONPATH", "")] if p)
    # The skin generator reads build/params.json, which the SDK build writes.
    if not (ROOT / "build" / "params.json").is_file():
        run([sys.executable, sdk_build, ROOT], env)
    force_env = dict(env, VITALEON_VARIANT="force", VITALEON_SAFE_RIGHT="1256")
    force_check = dict(env, VITALEON_SKIN=str(ROOT / "skins" / "TUI - Force.json"), VITALEON_SAFE_RIGHT="1256")
    steps = [
        ([tools, ROOT / "tools" / "generate_surface.py"], env),
        ([tools, ROOT / "tools" / "generate_surface.py"], force_env),
        ([tools, ROOT / "tools" / "generate_skin_plain.py"], env),
        ([tools, ROOT / "tools" / "generate_skin_variants.py"], env),
        ([tools, ROOT / "tools" / "select_skin.py", active_theme()], env),
        ([tools, ROOT / "tools" / "check_skin_json.py"], env),
        ([tools, ROOT / "tools" / "check_skin_refs.py", "--prune"], env),
        ([tools, ROOT / "tools" / "check_touch_targets.py"], env),
        ([tools, ROOT / "tools" / "check_touch_targets.py"], force_check),
    ]
    for argv, step_env in steps:
        run(argv, step_env)
    run([sys.executable, sdk_build, ROOT, *args], env)


if __name__ == "__main__":
    main()
