# ResoFilter — Cepstral Cross-Synthesis VST3

A pure audio-effect VST3 (no MIDI in/out) that cross-synthesizes two signals:

- **Main input (carrier)** — keeps its pitch and fine spectral detail.
- **Sidechain input (modulator)** — donates its spectral *envelope* (formant shape).
- **Amount** (0–100%) — how much of the carrier's envelope gets replaced by the
  modulator's. At 0% the signal passes through unmodified; at 100% the carrier
  is reshaped to sound like it's speaking/resonating through the modulator's
  timbre while keeping its own pitch.

Under the hood this is a windowed, overlap-add STFT effect: audio is captured
into 75%-overlapped analysis frames, each frame's cepstrum is blended between
the two inputs' envelopes below a fixed quefrency cutoff, and the result is
reconstructed via inverse FFT and normalized overlap-add. For a full
explanation of how the buffers, counters, and hop-triggered pipeline fit
together, see **[`docs/architecture.html`](docs/architecture.html)**
(open it in a browser) — it's a system-logic walkthrough, not a DSP theory doc.

## Prerequisites (Windows)

1. **Visual Studio 2022** (Community edition is fine) with the
   "Desktop development with C++" workload installed.
2. **CMake** (3.22+) — https://cmake.org/download/ (or `winget install Kitware.CMake`)
3. **Git**

## Build steps

```powershell
git clone https://github.com/juce-framework/JUCE.git --branch 7.0.12 --depth 1
# Place (or symlink) the JUCE folder inside this project directory, next to CMakeLists.txt,
# so the folder layout looks like:
#   ResoFilter/
#     CMakeLists.txt
#     Source/
#     JUCE/          <-- cloned here

cd ResoFilter
mkdir build
cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release
```

The build will produce:

```
build\ResoFilter_artefacts\Release\VST3\ResoFilter.vst3
```

## Install into Ableton

Copy (or the CMake script may already copy it for you, since
`COPY_PLUGIN_AFTER_BUILD TRUE` is set) `ResoFilter.vst3` into your VST3
folder, typically:

```
C:\Program Files\Common Files\VST3\
```

Then in Ableton Live: **Preferences > Plug-ins**, make sure your VST3
custom folder is enabled/scanned (or point it at the folder above), rescan,
and it'll show up under Plug-ins as "ResoFilter". Drop it on an audio track's
effects chain and enable the **Sidechain** input so you have something to
cross-synthesize against — with no sidechain connected the modulator is
treated as silence and the effect has nothing to blend in.

## Project layout

```
CMakeLists.txt                  JUCE plugin build configuration (VST3 target only)
Source/PluginProcessor.h/.cpp   Orchestration: JUCE glue, buffers/counters, parameters
Source/PluginEditor.h/.cpp      The GUI: single "Amount" knob
Source/ring_buffer.h            Generic circular-buffer index arithmetic
Source/dsp.h                    The math: FFT, cepstral smoothing, cross_synthesize
docs/architecture.html          How it's all wired together (open in a browser)
```

## Known limitations

- Plugin latency (roughly 4–7 analysis blocks) isn't reported to the host via
  `getLatencySamples()`, so hosts won't time-align it against other tracks.
- `cross_synthesize`'s internal FFT requires the analysis window (4× the
  host's block size) to be a power of two; non-power-of-two host block sizes
  aren't validated in release builds.
- The cepstral cutoff (100 Hz) isn't exposed as a parameter yet.
- Both inputs are downmixed to mono before analysis; stereo width isn't
  preserved in the output.

See `docs/architecture.html` for more detail on these.

## Ideas for extending it

- Expose the cepstral cutoff pitch as a parameter.
- Report latency to the host via `getLatencySamples()`.
- Process left/right channels independently instead of downmixing to mono.
- Add a dry/wet mix control separate from `alpha`, so the blend amount and
  the effect's presence in the signal can be automated independently.
