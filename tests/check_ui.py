#!/usr/bin/env python3
"""The chain_params served by the adapter against module.json, plus the pages
and help.  Usage: python -I tests/check_ui.py <dump_dir>"""
import json
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
dump = Path(sys.argv[1])
module = json.loads((root / "src/module.json").read_text(encoding="utf-8"))
chain = json.loads((dump / "chain_params.json").read_text(encoding="utf-8"))
caps = module["capabilities"]
hier = caps["ui_hierarchy"]
errors = []

if chain != caps["chain_params"]:
    errors.append("chain_params differ from module.json")
if (root / "module.json").read_bytes() != (root / "src/module.json").read_bytes():
    errors.append("the two module.json differ")
keys = [p["key"] for p in chain]
if len(keys) != len(set(keys)):
    errors.append("duplicate keys")
for name, level in hier["levels"].items():
    used = [k for k in level["knobs"] if k is not None] + [p for p in level["params"] if isinstance(p, str)]
    errors += ["%s: unknown key %s" % (name, k) for k in used if k not in keys]
    errors += ["%s: unknown level %s" % (name, p["level"]) for p in level["params"]
               if isinstance(p, dict) and p["level"] not in hier["levels"]]
    if len(level["knobs"]) > 8:
        errors.append("%s: more than 8 knobs" % name)
if [len(hier["levels"][k]["knobs"]) for k in hier["levels"]] != [8, 8, 8] or hier["levels"]["settings"]["knobs"][6:] != ["preset", "randomize"]:
    errors.append("not three pages of 8, with Preset and Randomize on knobs 7 and 8 of Settings")
if len((dump / "chain_params.json").read_bytes()) >= 4000:
    errors.append("chain_params is 4000 characters or more")
for name in ("src/module.json", "src/help.json"):
    if not (root / name).read_bytes().isascii():
        errors.append(name + " is not ASCII")
if len(module["description"]) > 110:
    errors.append("description over 110 characters")
errors += ["short_name > 5: " + p["key"] for p in chain if len(p["short_name"]) > 5]
help_json = json.loads((root / "src/help.json").read_text(encoding="utf-8"))
errors += ["help line > 20: " + line for c in help_json["children"]
           for line in c["lines"] if len(line) > 20]
text = json.dumps([module, help_json]).lower()
errors += ["brand name in module.json or help.json" for w in ("chase bliss", "generation loss", "electro-harmonix", "ehx", "roland", "sp-404") if w in text]
if subprocess.run([sys.executable, "-I", str(root / "scripts/gen_ui.py"), "--check"]).returncode:
    errors.append("generated files are stale")

preset = next(p for p in chain if p["key"] == "preset")
if len(preset["options"]) != 13 or preset["options"][1:4] != ["Fresh Tape", "Wide Drift", "Ambient Noise"]:
    errors.append("not 13 presets with Wide Drift and Ambient Noise as 3 and 4")

for e in errors:
    print("FAIL", e)
print("check_ui: %d params, %d levels, chain_params %d bytes, %d errors" %
      (len(chain), len(hier["levels"]), len((dump / "chain_params.json").read_bytes()), len(errors)))
sys.exit(1 if errors else 0)
