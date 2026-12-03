# Force Multi Compressor

Liberty multiband dynamics plug-in built with JUCE 8. The initial native build targets macOS ARM64 (AU and VST3) and Windows x64 (VST3), with a standalone test host target.

## Current implementation

- 3, 4 or 5 frequency bands with adjustable crossover frequencies, phase-aligned residual splitting and four low-pass slope choices; the factory bank includes 3-band, 4-band and 5-band presets.
- Clean Digital, Vintage VCA, FET, Opto, Vari-Mu and Adaptive compression response choices; the global selector applies a model to all bands or one target band, while each band algorithm remains independently host-automatable.
- Per-band threshold, ratio, attack, release, knee, makeup, wet mix, solo, mute, bypass and sidechain high-pass controls, with individual input, output and gain-reduction meters.
- Stereo, dual-mono and mid/side modes, with shared dynamics state at full stereo link; host automation and state recall through JUCE APVTS.
- 100 distinct factory programs organized by source and compression character, plus separately saved user preset XML files and working plug-in undo/redo.
- GitHub Actions builds macOS ARM64 AU/VST3 and Windows x64 VST3 artifacts and runs the DSP quality test.

The interface opens at the dimensions of the supplied 2048 × 1365 reference and can be resized. The live input/output spectrum uses a 2048-sample FFT; processing oversampling remains at 1x.

## Build locally

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
```

GitHub Actions publishes the installable plug-in bundles as workflow artifacts after each push to `main`.
