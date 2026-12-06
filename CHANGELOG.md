# Changelog

## 0.2.0

- **Windows** (x64) and **macOS** (universal: Apple silicon and Intel) builds.
- Every build is checked by drawing a picture with the filter inside a real OBS on each system.
- Spacing and size are kept sane even if a settings file is edited by hand.

## 0.1.0

First release.

- **Dot Image** video filter: redraws any source or scene as a grid of dots, entirely on the GPU.
- 10 dot shapes, including text art and a print-like mix that changes shape with brightness.
- Colours from the picture, one colour of your choice, or six palettes (thermal, neon, duotone, terminal, matrix, amber).
- Size follows brightness, brightness and contrast, shifted rows, scanlines, shimmer.
- Between the dots: see-through, black, or green / magenta / blue for Chroma Key.
- Linux x86_64 build.
