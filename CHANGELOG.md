# Changelog

## 0.4.0

New:

- **Strobe Poses**: what is moving gets frozen in place every so often and fades, leaving a fan of poses.
- **Heat Map**: places where things move warm up and glow, and cool down slowly.
- **Pushable Dots**: the picture as dots that movement pushes aside; they drift back into place.
- **Dot Transition**: a scene transition where the old scene turns to dots that rain, pop, ripple or sweep
  into the new one.
- Motion Trail and Motion Reveal: **Ignore sudden light changes** (on by default) and **Fade far from the
  movement first**.

## 0.3.0

**Dot Image is now Dot and Motion**: the same Dot Image filter (your saved settings still work), plus six new
filters that stack with it in any order:

- **Motion Trail**: keeps only what moves, fading slowly, in the picture's colours, one colour or a palette
  (coloured by how fresh the movement is, or by brightness).
- **Glow**: a soft neon bloom around the bright parts.
- **Echo**: movement leaves copies that grow, turn or drift as they fade.
- **Outline**: neon lines along edges (one colour, a palette, or a rainbow by direction).
- **Colour Map**: any source in the palettes.
- **Motion Reveal**: shows a source only where another source moves.

Updating from Dot Image 0.2.0: delete the old `dotimage-obs` plugin folder first (two copies would clash).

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
