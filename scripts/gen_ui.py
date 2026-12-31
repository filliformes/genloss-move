#!/usr/bin/env python3
"""Writes module.json, src/module.json and src/dsp/ui_tables.h from the
parameter table (GL_PARAMS) in src/engine/genloss.h and the preset names in
src/engine/presets.h.

    python -I scripts/gen_ui.py          (write)
    python -I scripts/gen_ui.py --check  (fail if stale)

Do not edit the generated files by hand.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = "0.1.0"
MIN_HOST = "1.9.0"   # same value in the Schwung catalog
DESCRIPTION = "Cassette wear, hiss, crackle, band-pass filter and a pumping compressor"

# (level key, page name, keys): 8 knobs at most, "-" = an empty knob, the first page is root
PAGES = [
    ("root", "Tape", "mix age noise crackle wow wow_rate flutter flut_rate"),
    ("drive", "Drive", "gain_type gain filter cutoff comp_level attack release sustain"),
    ("settings", "Settings", "noise_gate spread drops snags dry_type classic preset randomize"),
]
SHORT = dict(mix="MIX", age="AGE", noise="NOISE", crackle="CRKL", wow="WOW", wow_rate="WOWHZ",
             flutter="FLUT", flut_rate="FLTHZ", gain_type="TYPE", gain="GAIN", filter="SHAPE",
             cutoff="CUT", comp_level="LEVEL", attack="ATK", release="REL", sustain="SUST",
             noise_gate="GATE", spread="SPRD", drops="DROPS", snags="SNAGS", dry_type="DRY", classic="CLASC")
UNITS = dict(age="yr", wow_rate="Hz", flut_rate="Hz", comp_level="dB")


def number(text):
    v = float(text.strip().rstrip("fF"))
    return int(v) if v == int(v) else v


def read_params():
    src = (ROOT / "src/engine/genloss.h").read_text(encoding="utf-8")
    m = re.search(r"#define GL_PARAMS\(X\)(.*?[^\\])\n", src, flags=re.S)
    if not m:
        sys.exit("gen_ui: GL_PARAMS not found")
    body = m.group(1)
    row = re.compile(r'X\(\s*(\w+)\s*,\s*"(\w+)"\s*,\s*"([^"\\]*)"\s*,([^,]+),([^,]+),([^,]+),([^,]+),'
                     r'\s*("[^"\\]*"|0)\s*\)')
    rows = row.findall(body)
    if not rows or len(rows) != len(re.findall(r"X\(", body)):
        sys.exit("gen_ui: cannot read every GL_PARAMS row")
    out = []
    for ident, key, label, lo, hi, de, step, names in rows:
        out.append(dict(id=ident, key=key, label=label, min=number(lo), max=number(hi),
                        default=number(de), step=number(step),
                        options=None if names == "0" else names[1:-1].split("|")))
    return out


# A button, not a value: two options and access "write" make every Schwung screen fire it on a turn or a push.
BUTTON = dict(id="BUTTON", key="randomize", json=dict(
    key="randomize", name="Randomize", short_name="RAND", type="enum", options=["-", "Go!"], default="-", access="write"))


def read_presets():
    src = (ROOT / "src/engine/presets.h").read_text(encoding="utf-8")
    names = re.findall(r'^ X\("([^"\\|]+)"', src, flags=re.M)
    if not names or len(names) != len(set(names)) or max(map(len, names)) > 14:
        sys.exit("gen_ui: preset names must be unique, 14 characters at most")
    return names


# Schwung knows the key "preset": it stays out of scenes, automation and Learn, and the other knobs are read again after it.
PRESET = dict(id="PRESET", key="preset", json=dict(
    key="preset", name="Preset", short_name="PRST", type="enum", options=read_presets(), default=read_presets()[0]))


def chain_entry(p):
    if "json" in p:
        return p["json"]
    j = dict(key=p["key"], name=p["label"], short_name=SHORT[p["key"]])
    if p["options"]:
        j.update(type="enum", options=p["options"], default=p["options"][int(p["default"])])
        if p["options"] == ["Off", "On"]:
            j["viz"] = {"kind": "switch"}
        return j
    j.update(type="int" if p["step"] >= 1 else "float", min=p["min"], max=p["max"],
             step=p["step"], default=p["default"])
    if p["key"] in UNITS:
        j["unit"] = UNITS[p["key"]]
    if p["key"] in ("attack", "release", "sustain"):    # a compressor: Schwung would draw an ADSR envelope
        j["viz"] = False
    return j


def hierarchy():
    levels = {}
    for key, name, keys in PAGES:
        levels[key] = {"name": name, "knobs": [None if k == "-" else k for k in keys.split()],
                       "params": [k for k in keys.split() if k != "-"]}
    levels["root"]["params"] = levels["root"]["params"] + [
        {"level": k, "label": n} for k, n, _ in PAGES[1:]]
    return {"modes": None, "levels": levels}


def compact(obj):
    return json.dumps(obj, separators=(",", ":"))


def build():
    params = read_params() + [PRESET, BUTTON]
    by_key = {p["key"]: p for p in params}
    paged = [k for _, _, keys in PAGES for k in keys.split() if k != "-"]
    if sorted(paged) != sorted(by_key):
        sys.exit("gen_ui: pages and GL_PARAMS differ: %s" % sorted(set(paged) ^ set(by_key)))
    chain = [chain_entry(p) for p in params]

    module = {
        "id": "genloss", "name": "GenLoss", "abbrev": "GENLOS", "version": VERSION,
        "description": DESCRIPTION, "author": "Filliformes", "license": "MIT",
        "dsp": "genloss.so", "api_version": 2, "min_host_version": MIN_HOST,
        "component_type": "audio_fx",
        "capabilities": {"chainable": True, "component_type": "audio_fx",
                         "ui_hierarchy": hierarchy(), "chain_params": chain},
    }
    text = json.dumps(module, indent=2) + "\n"

    h = ["/* GENERATED by scripts/gen_ui.py - do not edit. */",
         "#ifndef GENLOSS_UI_TABLES_H", "#define GENLOSS_UI_TABLES_H", "",
         "#define UI_PAGES %d" % len(PAGES),
         "#define UI_PARAM_COUNT %d" % (len(params) - 2),
         "/* knobs with no engine parameter behind them */",
         "#define GL_PRESET GL_COUNT", "#define GL_BUTTON (GL_COUNT + 1)    /* Randomize */", "",
         "static const char *const UI_PAGE_KEY[UI_PAGES] = {%s};" %
         ", ".join(json.dumps(k) for k, _, _ in PAGES),
         "static const char *const UI_PAGE_NAME[UI_PAGES] = {%s};" %
         ", ".join(json.dumps(n) for _, n, _ in PAGES), "",
         "/* knob 1..8 of each page; -1 = empty */",
         "static const int UI_KNOBS[UI_PAGES][8] = {"]
    for _, _, keys in PAGES:
        ids = ["-1" if k == "-" else "GL_" + by_key[k]["id"] for k in keys.split()]
        h.append("    {%s}," % ", ".join(ids + ["-1"] * (8 - len(ids))))
    h += ["};", "", "static const char CHAIN_PARAMS[] =", '    "["']
    for i, c in enumerate(chain):
        h.append("    " + json.dumps(compact(c) + ("," if i < len(chain) - 1 else "")))
    h += ['    "]";', "", "#endif", ""]

    return {ROOT / "module.json": text, ROOT / "src/module.json": text,
            ROOT / "src/dsp/ui_tables.h": "\n".join(h)}


def main():
    check = "--check" in sys.argv[1:]
    stale = []
    for path, text in build().items():
        if check:
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                stale.append(path.relative_to(ROOT).as_posix())
        else:
            path.write_text(text, encoding="utf-8", newline="\n")
            print("wrote", path.relative_to(ROOT).as_posix())
    if stale:
        sys.exit("gen_ui: stale, re-run scripts/gen_ui.py: " + ", ".join(stale))


if __name__ == "__main__":
    main()
