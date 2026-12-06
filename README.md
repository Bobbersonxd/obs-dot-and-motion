<p align="center">
  <img src="docs/images/header.png" alt="Dot Image: turn anything in OBS into dots" width="100%">
</p>

<p align="center">
  <a href="https://github.com/Bobbersonxd/obs-dot-image/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Bobbersonxd/obs-dot-image?label=download&color=white&labelColor=111"></a>
  <a href="https://github.com/Bobbersonxd/obs-dot-image/actions/workflows/build.yml"><img alt="Build" src="https://img.shields.io/github/actions/workflow/status/Bobbersonxd/obs-dot-image/build.yml?labelColor=111"></a>
  <img alt="OBS 31 or newer" src="https://img.shields.io/badge/OBS-31%2B-white?labelColor=111">
  <img alt="Windows, macOS, Linux" src="https://img.shields.io/badge/platform-Windows%20%7C%20macOS%20%7C%20Linux-white?labelColor=111">
  <a href="LICENSE"><img alt="MIT licence" src="https://img.shields.io/badge/licence-MIT-white?labelColor=111"></a>
</p>

**Dot Image** is a free filter for [OBS Studio](https://obsproject.com) that redraws your webcam, a game, a
window or a whole scene as a grid of dots, live, on the graphics card. Halftone print, LED wall, terminal
text art, thermal camera: pick a look, drop it on a source, done.

<p align="center">
  <img src="docs/images/before-after.png" alt="A portrait before and after the Dot Image filter" width="720">
</p>

## Looks

<p align="center">
  <img src="docs/images/looks.png" alt="Six looks: circles, colour from the picture, text art, inverted print, hexagons with a thermal palette, stars with neon and scanlines" width="100%">
</p>

Every picture on this page was drawn by the plugin itself.

- **10 dot shapes**: circle, square, diamond, hexagon, triangle, plus, ring, star, *print* (changes shape
  with brightness, like a newspaper photo) and *text art* (`. : - = + * # % @`).
- **Colours**: keep the picture's own colours, use one colour of your choice, or a palette:
  thermal, neon, duotone, terminal, matrix, amber.
- **Size follows brightness**, so bright parts are big dots and shadows are tiny ones (or turn it off for an
  even LED grid).
- **Between the dots**: see-through (to layer it over other sources), black, or green / magenta / blue
  ready for OBS's *Chroma Key*.
- Inverted (dark dots on white), shifted rows, scanlines, and a slow shimmer.
- Light: one small shader on the graphics card, no copies to the CPU.

## Install

Download the file for your system from the
[latest release](https://github.com/Bobbersonxd/obs-dot-image/releases/latest), then:

<details open>
<summary><b>Windows</b></summary>

1. Unzip `dotimage-obs-…-windows-x64.zip`.
2. Move the `dotimage-obs` folder into `C:\ProgramData\obs-studio\plugins`
   (create the `plugins` folder if it isn't there).
   You should end up with `C:\ProgramData\obs-studio\plugins\dotimage-obs\bin\64bit\dotimage-obs.dll`.
3. Restart OBS.

</details>

<details open>
<summary><b>macOS</b> (Apple silicon and Intel)</summary>

1. Unzip `dotimage-obs-…-macos-universal.zip`.
2. Move `dotimage-obs.plugin` into `~/Library/Application Support/obs-studio/plugins`
   (in Finder: Go > Go to Folder…, paste that path; create `plugins` if it isn't there).
3. The plugin isn't signed by Apple yet, so macOS may block it. If OBS doesn't list Dot Image, run this
   once in Terminal, then restart OBS:

   ```bash
   xattr -dr com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/dotimage-obs.plugin
   ```

</details>

<details open>
<summary><b>Linux</b></summary>

1. Unpack it into your OBS plugins folder:

   ```bash
   mkdir -p ~/.config/obs-studio/plugins
   tar -xzf dotimage-obs-*-linux-x86_64.tar.gz -C ~/.config/obs-studio/plugins
   ```

   You should now have `~/.config/obs-studio/plugins/dotimage-obs/bin/64bit/dotimage-obs.so`.
2. Restart OBS.

Flatpak OBS: use `~/.var/app/com.obsproject.Studio/config/obs-studio/plugins` instead (not tested yet;
please open an issue and say if it works).

</details>

Needs OBS 31 or newer on Windows and macOS, OBS 30 or newer on Linux.

## Use it

1. In **Sources**, right-click the thing you want in dots (your webcam, say) and choose **Filters**.
   To turn a whole scene into dots, right-click the scene in **Scenes** instead.
2. Under **Effect Filters** (the lower list), click **+** and pick **Dot Image**.
3. Change the settings on the right; the preview updates as you go.

> The filter needs a picture to work on. If you see nothing, check that the source itself shows something
> with the filter switched off (the eye icon in the Filters window).

### Settings

| Setting | What it does |
|---|---|
| Dot spacing | Distance between dots in pixels. Bigger = chunkier, more abstract. |
| Dot size | 1 = neighbouring dots just touch. |
| Brighter dots are bigger | 0 = every dot the same size, 1 = full halftone. |
| Dot shape | Circle … star, *By brightness (like print)*, or *Text art*. |
| Colours | From the picture, one colour, or a palette. |
| Brightness, Contrast | Applied before the dots are drawn. |
| Between the dots | See-through, black, or a Chroma Key colour. |
| Inverted | Dark dots on a light background. |
| Shift every other row | Honeycomb layout; looks best with circles and hexagons. |
| Scanlines | Darkens every third pixel row, like an old monitor. |
| Shimmer | Dots swell and shrink in slow waves. |

### Tips

- **Shapes need room.** Stars, rings and text art read best with a spacing of 14 or more.
- **Dots over your normal camera**: set *Between the dots* to see-through, then put the dotted source above
  a second copy of the camera, or above a background.
- **Only dots, no background**: set *Between the dots* to green and add OBS's *Chroma Key* filter after
  Dot Image.
- **Whole-scene looks**: putting the filter on a scene restyles everything in it at once, overlays included.

## Build from source

**Linux**: you need CMake, a C compiler and OBS's development files (`libobs-dev` on Debian and Ubuntu;
included in the `obs-studio` package on Arch).

```bash
git clone https://github.com/Bobbersonxd/obs-dot-image.git
cd obs-dot-image
./install.sh
```

`install.sh` builds the plugin and copies it into `~/.config/obs-studio/plugins/dotimage-obs`.
Set `OBS_PLUGINS` to install somewhere else.

**Windows** (Visual Studio 2022) and **macOS** (Xcode 16): the build uses
[OBS's plugin template](https://github.com/obsproject/obs-plugintemplate) setup, which downloads the OBS
sources and dependencies named in `buildspec.json` for you:

```bash
cmake --preset windows-x64      # or: cmake --preset macos
cmake --build build_x64 --config Release      # or: build_macos
```

Every push is built and checked on all three systems by GitHub Actions: the filter is loaded into a real
copy of OBS and has to draw a picture (Direct3D 11 on Windows, OpenGL on macOS and Linux).

### How it works

The whole look is one OBS effect file, [`data/dotimage.effect`](data/dotimage.effect). For each pixel the
shader works out which dot cell it is in, averages the picture under that cell, then decides whether the
pixel is inside the dot's shape at the size that brightness asks for. The C side
([`src/dotimage-filter.c`](src/dotimage-filter.c)) only registers the filter, builds the settings panel and
hands the values to the shader.

Adding a shape or palette means one more branch in `shape_d` or `palette` in the effect file, plus one line
in the list in the C file. Pull requests welcome.

## Roadmap

- Signed macOS build, so no Terminal step is needed
- Presets you can save and switch with a hotkey
- People-aware effects (dots only on you, outlines, trails), brought over from the
  Dot Image desktop app
- Animated transitions between looks

Ideas welcome: open an issue with the *Idea for a look* template.

## Credits

Portraits used in the pictures above, all public domain: Abraham Lincoln by Alexander Gardner (1863),
Mark Twain by A. F. Bradley (1907), Thomas Edison by Louis Bachrach (c. 1922), Neil Armstrong by NASA (1969),
all via Wikimedia Commons. NASA does not endorse this project.

## Licence

[MIT](LICENSE). OBS Studio itself is GPL-2.0; a compiled copy of this plugin is loaded into OBS and used
under OBS's licence terms.
