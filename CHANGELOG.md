# Changelog

## Unreleased

- **Spiro Patterns** (a new source): spirograph-style patterns with glowing lines on a see-through background,
  each drawn in exactly the time you set, then held and faded out. Random, or one of six designs (Spirograph,
  Outer Gear, Harmonograph, Lissajous, Rose, Epicycles) with its own sliders. Line thickness, glow, colours,
  fading lines, the gears shown or not, see-through or black background. Checked like the rest (every design
  draws; a pattern finishes on time).

## 0.7.2

- **Trigger: one list says what it controls.** "What follows this Trigger" now has *This whole source* as its
  first tick box, then the source's filters. The separate "What appears" choice and the "Follow the Trigger" tick
  box in each filter are gone; what was set with them is kept.

## 0.7.1

- **Trigger: a list of the source's other filters**, each with a tick box, to link them from one place. Two
  Triggers on one source can each have their own filters.
- **Which microphone**: every sound-listening filter can listen to one of OBS's microphones, not only all of them.
- The sound tick boxes now read "Listen to ..." everywhere.
- **Beat Pop**: more colours (the rainbow in turn, pastel, neon, warm, cool, or a mix of up to four colours of
  your own), and shapes can be drawn as outlines, or some filled and some outlined. The heart is redrawn (crisper).

## 0.7.0

New:

- **Trigger** filter and a **Follow the Trigger** tick box on every filter: sound, movement, either or both make
  effects (or a whole source) appear. With the box unticked, filters work exactly as before.
- **Beat Pop**: stars, hearts or a picture of your own pop up on every beat.
- **Talking Avatar** (a source): one picture while quiet, another while you talk.
- **Censor**: big pixels, a blur, a bar or a bar with a word ("CENSORED") over a box you place, wherever things
  move, or the whole picture.
- **Sparks** can burst on the beat (*Bursts with the Trigger*).

Under the hood:

- One script runs every check on Linux, macOS and Windows; Linux is now checked on GitHub too.

## 0.6.1

- **Sound Pulse** can listen to desktop audio, the microphone and (on Windows) Discord, each alone or mixed
  together, plus any other source. Settings saved with 0.6.0 keep working.

## 0.6.0

New:

- **Sparks**: moving edges throw off glowing sparks that fly out, fall and burn out.
- **Sound Pulse**: the picture pulses to the sound of a source you pick (bass only, or any sound).
- **Flying Dots** styles from the Dot Image app: **Take** (the dots furthest from the movement go first) and
  **Takes and gives back** (dots fly home to the picture when they fade).
- **Windows installer**: `dot-and-motion-…-windows-x64-installer.exe` (the zip is still there).
- New header art.

## 0.5.0

New:

- **Flying Dots**: dots light up where things move, and each new one flies in from a nearby dot that is no
  longer needed (*Flow*), or the still picture is made of dots that movement pulls away (*Gather*).
- **Smoke**: movement gives off smoke that rises, swirls and fades.
- **Pushable Dots** can use every Dot Image shape, text art included.
- README: how to make the motion filters react only to people, with the Background Removal plugin.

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
