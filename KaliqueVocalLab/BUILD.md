# Building Kalique Vocal Lab

## What you need

| | |
|---|---|
| CMake | 3.22 or newer |
| Compiler | MSVC 2022, Xcode 14+, or GCC 11+ / Clang 14+ — anything with C++17 |
| Git | CMake fetches JUCE and Rubber Band over the network on the first configure |
| Disk | about 1.5 GB for the dependency checkouts and the build tree |

Nothing else has to be installed. JUCE 7.0.12 and Rubber Band v3.3.0 are
fetched automatically and pinned to those exact tags.

## The short version

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The first configure clones two repositories and takes a few minutes. Later
configures reuse them.

## Where the plug-in lands

```
build/KaliqueVocalLab_artefacts/Release/VST3/Kalique Vocal Lab.vst3
build/KaliqueVocalLab_artefacts/Release/Standalone/Kalique Vocal Lab[.exe]
build/KaliqueVocalLab_artefacts/Release/AU/Kalique Vocal Lab.component   (macOS only)
```

`COPY_PLUGIN_AFTER_BUILD` is on by default, so the build also installs the
plug-in into the system folder for its format. Turn it off with
`-DKVL_COPY_PLUGIN_AFTER_BUILD=OFF` if you would rather copy it yourself.

On Windows the VST3 goes to `C:\Program Files\Common Files\VST3`, which needs
an elevated shell; without one the build still succeeds and the copy step is
skipped with a warning. Point FL Studio at the `build` path instead, or run
the build from an administrator prompt.

## Useful options

| Option | Default | What it does |
|---|---|---|
| `-DJUCE_DIR=/path/to/JUCE` | unset | Use a JUCE checkout you already have instead of fetching one. It must be 7.0.x. |
| `-DKVL_JUCE_TAG=7.0.12` | `7.0.12` | The JUCE tag to fetch. |
| `-DKVL_RUBBERBAND_TAG=v3.3.0` | `v3.3.0` | The Rubber Band tag to fetch. |
| `-DKVL_BUILD_TESTS=OFF` | `ON` | Skip the offline verification harness. |
| `-DKVL_COPY_PLUGIN_AFTER_BUILD=OFF` | `ON` | Do not install into the system plug-in folder. |

## Running the tests

```bash
python3 Tests/test_presets.py
./build/KaliqueVocalLabVerify_artefacts/Release/KaliqueVocalLabVerify
```

The Python script checks `presets.json` against what the plug-in expects of
it. The C++ harness renders audio through the real processor and checks
level, DC, NaN, latency, bypass clicks, pitch snapping, the dynamic EQ and
the analyser. Both exit non-zero on failure, so they drop straight into CI.
See `TEST-REPORT.md` for the last recorded run.

The C++ harness builds a window for its interface tests, so on a headless
Linux box run it under `xvfb-run`. It can also render all four interface
states to PNGs with audio flowing through them, which is how the interface
gets checked on a machine with no sound card:

```bash
xvfb-run ./build/KaliqueVocalLabVerify_artefacts/Release/KaliqueVocalLabVerify --screenshot shots
```

That writes `liquid-light`, `liquid-light-details`, `liquid-dark-details`
and `classic`.

## If the build fails

**`Rubber Band was fetched but single/RubberBandSingle.cpp is missing`** — the
Rubber Band checkout is incomplete or the tag moved. Delete
`build/_deps/rubberband-*` and configure again. The build stops here on
purpose rather than falling back to a fake pitch shifter.

**A network error during configure** — both dependencies come from GitHub over
HTTPS. On a machine without access, clone them by hand and point at JUCE with
`-DJUCE_DIR`; Rubber Band can be placed at `build/_deps/rubberband-src`
before configuring.

**`No CMAKE_CXX_COMPILER could be found` on Windows** — run the configure from
a "Developer Command Prompt for VS 2022", or add `-G "Visual Studio 17 2022"`.
