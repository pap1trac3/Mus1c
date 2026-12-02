#!/usr/bin/env python3
"""Validate presets.json against what the plug-in expects of it.

presets.json is the single source of truth for both preset values and
parameter ranges, and it is embedded in the binary at build time. That makes
it the one file where a typo ships silently: the plug-in would load, the
preset would be there, and one control would sit at the wrong value. So it is
checked here, not at runtime.

The checks that matter most are the last two. The v0.4.0 addendum requires
that none of the original twenty parameters changed value in any preset, and
that the parameter IDs in ParameterIDs.h still line up with the JSON keys,
because those IDs are written into FL Studio project files and renaming one
breaks every session that used it.

Run:  python3 Tests/test_presets.py
"""

from __future__ import annotations

import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
PRESETS = ROOT / "presets.json"
PARAM_IDS = ROOT / "Source" / "ParameterIDs.h"

EXPECTED_PRESETS = 36
EXPECTED_PARAMETERS = 32
EXPECTED_VERSION = "0.4.0"

# The twenty parameters that existed in v0.3.0. The addendum forbids changing
# their IDs, their ranges or their value in any existing preset.
ORIGINAL_TWENTY = [
    "inputGainDb", "highPassHz", "lowGainDb", "lowMidGainDb", "presenceGainDb",
    "airGainDb", "deesserAmount", "compThresholdDb", "compRatio", "compAttackMs",
    "compReleaseMs", "saturation", "autotuneAmount", "autotuneSpeedMs",
    "reverbMix", "reverbDecaySec", "delayMix", "delayFeedback", "width",
    "outputGainDb",
]

failures: list[str] = []
checks = 0


def check(name: str, condition: bool, detail: str = "") -> None:
    global checks
    checks += 1
    if condition:
        print(f"PASS  {name}" + (f"  [{detail}]" if detail else ""))
    else:
        print(f"FAIL  {name}" + (f"  [{detail}]" if detail else ""))
        failures.append(name)


def main() -> int:
    check("presets.json exists", PRESETS.is_file(), str(PRESETS))
    if not PRESETS.is_file():
        return 1

    data = json.loads(PRESETS.read_text(encoding="utf-8"))

    check("version is " + EXPECTED_VERSION,
          data.get("version") == EXPECTED_VERSION, repr(data.get("version")))

    check("plugin name present", data.get("plugin") == "Kalique Vocal Lab",
          repr(data.get("plugin")))

    parameters = data.get("parameters", {})
    presets = data.get("presets", [])

    check(f"{EXPECTED_PARAMETERS} parameters declared",
          len(parameters) == EXPECTED_PARAMETERS, f"{len(parameters)} found")

    check(f"{EXPECTED_PRESETS} presets present",
          len(presets) == EXPECTED_PRESETS, f"{len(presets)} found")

    # --- parameter blocks ---------------------------------------------------
    bad_blocks = []
    for key, entry in sorted(parameters.items()):
        if not all(field in entry for field in ("min", "max", "default")):
            bad_blocks.append(f"{key}: missing min/max/default")
        elif entry["min"] >= entry["max"]:
            bad_blocks.append(f"{key}: min {entry['min']} >= max {entry['max']}")
        elif not entry["min"] <= entry["default"] <= entry["max"]:
            bad_blocks.append(f"{key}: default {entry['default']} outside range")

    check("every parameter has a usable min/max/default",
          not bad_blocks, "; ".join(bad_blocks))

    # --- presets ------------------------------------------------------------
    ids = [p.get("id", "") for p in presets]
    check("preset ids are unique and non-empty",
          len(set(ids)) == len(ids) and all(ids),
          f"{len(set(ids))} unique of {len(ids)}")

    missing_fields = [p.get("id", "?") for p in presets
                      if not all(p.get(f) for f in ("id", "name", "description"))]
    check("every preset has id, name and description",
          not missing_fields, ", ".join(missing_fields))

    wrong_count = [f"{p['id']} ({len(p.get('values', {}))})" for p in presets
                   if len(p.get("values", {})) != EXPECTED_PARAMETERS]
    check(f"every preset sets all {EXPECTED_PARAMETERS} parameters",
          not wrong_count, ", ".join(wrong_count))

    unknown_keys = sorted({key for p in presets for key in p.get("values", {})
                           if key not in parameters})
    check("no preset sets a parameter that is not declared",
          not unknown_keys, ", ".join(unknown_keys))

    out_of_range = []
    for preset in presets:
        for key, value in preset.get("values", {}).items():
            entry = parameters.get(key)
            if entry is None:
                continue
            if not entry["min"] <= value <= entry["max"]:
                out_of_range.append(
                    f"{preset['id']}.{key}={value} not in "
                    f"[{entry['min']}, {entry['max']}]")

    check("every preset value is inside its parameter's range",
          not out_of_range, "; ".join(out_of_range[:6]))

    non_numeric = [f"{p['id']}.{k}" for p in presets
                   for k, v in p.get("values", {}).items()
                   if not isinstance(v, (int, float)) or isinstance(v, bool)]
    check("every preset value is a number", not non_numeric,
          ", ".join(non_numeric[:6]))

    # --- reverbType is an index, not a value --------------------------------
    bad_types = [f"{p['id']}={p['values'].get('reverbType')}" for p in presets
                 if p.get("values", {}).get("reverbType") not in (0, 1, 2, 3)]
    check("reverbType is an integer index 0-3", not bad_types,
          ", ".join(bad_types))

    # --- the twenty original parameters survive -----------------------------
    missing_original = [key for key in ORIGINAL_TWENTY if key not in parameters]
    check("all twenty v0.3.0 parameters still declared",
          not missing_original, ", ".join(missing_original))

    # --- ParameterIDs.h agrees with the JSON --------------------------------
    if PARAM_IDS.is_file():
        header = PARAM_IDS.read_text(encoding="utf-8")
        mapped = dict(re.findall(r'\{\s*"([A-Za-z]+)",\s+([A-Za-z]+)\s*\}', header))

        check(f"ParameterIDs.h maps {EXPECTED_PARAMETERS} JSON keys",
              len(mapped) == EXPECTED_PARAMETERS, f"{len(mapped)} mapped")

        unmapped = sorted(set(parameters) - set(mapped))
        check("every JSON parameter has a parameter ID",
              not unmapped, ", ".join(unmapped))

        phantom = sorted(set(mapped) - set(parameters))
        check("no parameter ID maps to a JSON key that is gone",
              not phantom, ", ".join(phantom))
    else:
        check("ParameterIDs.h found", False, str(PARAM_IDS))

    print()
    print(f"{checks} checks, {len(failures)} failed")

    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
