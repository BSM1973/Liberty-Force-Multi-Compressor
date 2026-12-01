# Force Multi Compressor

Liberty multiband dynamics plug-in built with JUCE 8. The initial native build targets macOS ARM64 (AU and VST3) and Windows x64 (VST3), with a standalone test host target.

## Current implementation

- 3, 4 or 5 frequency bands with adjustable crossover frequencies and selectable 12–48 dB/oct low-pass order. Each high band is the phase-aligned residual, so the split recombines without a crossover notch or level jump.
- Clean Digital, Vintage VCA, FET, Opto, Vari-Mu and Adaptive compression response choices, globally and per band.
- Per-band threshold, ratio, attack, release, knee, makeup, wet mix, solo, mute, bypass and sidechain high-pass controls.
- Stereo, dual-mono and mid/side modes; host automation and state recall through JUCE APVTS.
- 100 distinct factory programs organized by source and compression character, plus separately saved user preset XML files.
- GitHub Actions builds macOS ARM64 AU/VST3 and Windows x64 VST3 artifacts and runs the DSP quality test.

The interface opens at the dimensions of the supplied 2048 × 1365 reference and can be resized. Oversampling currently remains at 1x.

## Build locally

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
```

GitHub Actions publishes the installable plug-in bundles as workflow artifacts after each push to `main`.
