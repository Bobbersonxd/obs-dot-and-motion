<p align="center">
  <img src="docs/images/header.png" alt="Dot and Motion: dots, movement and neon looks for OBS" width="100%">
</p>

<p align="center">
  <a href="https://github.com/Bobbersonxd/obs-dot-and-motion/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Bobbersonxd/obs-dot-and-motion?label=download&color=white&labelColor=111"></a>
  <a href="https://github.com/Bobbersonxd/obs-dot-and-motion/actions/workflows/build.yml"><img alt="Build" src="https://img.shields.io/github/actions/workflow/status/Bobbersonxd/obs-dot-and-motion/build.yml?labelColor=111"></a>
  <img alt="OBS 31 or newer" src="https://img.shields.io/badge/OBS-31%2B-white?labelColor=111">
  <img alt="Windows, macOS, Linux" src="https://img.shields.io/badge/platform-Windows%20%7C%20macOS%20%7C%20Linux-white?labelColor=111">
  <a href="LICENSE"><img alt="MIT licence" src="https://img.shields.io/badge/licence-MIT-white?labelColor=111"></a>
</p>

**Dot and Motion** is a free set of filters for [OBS Studio](https://obsproject.com) for dots, movement and
neon looks. They run live on the graphics card, on your webcam, a game, a window or a whole scene, and they
stack in any order.

| Filter | What it does |
|---|---|
| **Dot Image** | Redraws the picture as a grid of dots: halftone print, LED wall, text art, thermal camera. |
| **Motion Trail** | Keeps only what moves. Still parts become see-through; what moved fades slowly, leaving a trail. |
| **Glow** | A soft neon bloom around the bright parts. |
| **Echo** | Feeds the picture back into itself: movement leaves copies that grow, turn or drift as they fade. |
| **Outline** | Neon lines along the edges of things, in one colour, a palette, or a rainbow by direction. |
| **Colour Map** | Repaints the picture with a palette (Neon, Thermal, Duotone, Terminal, Matrix, Amber). |
| **Motion Reveal** | Shows a source only where *another* source moves: wave at your webcam and a background shows through. |
| **Strobe Poses** | Every so often, what is moving is frozen in place and left to fade: a wave of your arm leaves a fan of poses. |
| **Heat Map** | Places where things move slowly warm up and glow, then cool down, showing the paths walked over a stream. |
| **Pushable Dots** | The picture as dots that movement pushes aside like sand; they drift back into place. |
| **Flying Dots** | Dots light up where things move, and each new one flies in from a nearby dot that is no longer needed. |
| **Smoke** | Movement gives off smoke in its own colours, which rises, swirls and fades. |
| **Sparks** | Moving edges throw off glowing sparks that fly out, fall and burn out. |
| **Sound Pulse** | The picture pulses to the sound of a source you pick (microphone, music, desktop audio). |
| **Beat Pop** | On every beat, stars, hearts or a picture of your own (an emoji, a logo) pop up over the picture and fade. |
| **Censor** | Hides part of the picture behind big pixels, a blur, a bar, or a bar with a word on it ("CENSORED", or your own). |
| **Trigger** | Makes things appear on cue. Sound, movement, either or both set it off; then whatever you tick in its list (other filters on the source, or the whole source) shows only while it is set off. |

And two **sources**:

| Source | What it does |
|---|---|
| **Talking Avatar** | Shows one picture while you are quiet and another while you talk, with a little bounce. |
| **Spiro Patterns** | Draws spirograph-style patterns with glowing lines on a see-through background, each in exactly the time you set: gears in a ring, harmonograph, Lissajous, roses, epicycles, or a random one each time. |

And one **scene transition**:

| Transition | What it does |
|---|---|
| **Dot Transition** | The old scene turns into dots, which rain in, pop, ripple out or sweep across into the new scene. |

Stacks to start with, on a webcam:
- **Trigger** (Set off by: Sound) → **Sparks** + **Glow**, both ticked in the Trigger's list: sparks and glow
  only while you talk or the music plays.
- **Motion Trail** (Colours: Neon) → **Dot Image** (Between the dots: see-through): only what moves, in dots.
- **Motion Trail** (Colours: Neon) → **Echo** (Echoes go: behind) → **Glow**: neon streaks.
- **Strobe Poses** (Behind the poses: nothing; Pose colours: Neon) → **Glow**: dance moves as neon ghosts.
- A **Spiro Patterns** source over your camera, with **Glow** → **Echo** on it: glowing patterns drawing
  themselves in a corner, a new one every 30 seconds.

<p align="center">
  <img src="docs/images/before-after.png" alt="A portrait before and after the Dot Image filter" width="720">
</p>

## Motion effects

Two glowing balls looping over a still portrait, about four seconds in, through each motion effect (and Dot
Transition, halfway from the portrait to another picture):

<p align="center">
  <img src="docs/images/motion.png" alt="Nine panels: Motion Trail, Strobe Poses, Heat Map, Smoke, Pushable Dots, Flying Dots in Flow and Gather styles, Motion Trail into Echo into Glow, and Dot Transition halfway" width="100%">
</p>

Flying Dots moving: in *Flow* the dots fly over from where the movement was to where it is now; in *Gather*
they are pulled out of the still picture.

<p align="center">
  <img src="docs/images/flying-dots.gif" alt="Animation: Flying Dots in Flow and Gather styles following two moving balls" width="100%">
</p>

## Spiro Patterns

A source of its own, so it is a layer: put it over a webcam or a game, move and resize it, and put any filter
on it (Spiro Patterns → **Glow** → **Echo** is a good start). Each pattern is drawn, held, faded out, and the
next one starts.

<p align="center">
  <img src="docs/images/spiro.png" alt="Six patterns: a spirograph with its gears showing, an outer gear, a harmonograph, a glowing Lissajous figure, a thick glowing rose and five-fold epicycles with their circles" width="100%">
</p>

<p align="center">
  <img src="docs/images/spiro.gif" alt="Animation: a gear rolling inside a ring draws a star pattern, line by line" width="320">
</p>

- **Pattern**: *Random* (a new design and new settings every time), or one design with its own sliders:
  Spirograph (gear teeth, ring teeth, pen hole), Outer Gear, Harmonograph, Lissajous, Rose, Epicycles.
- **Each pattern takes**: every pattern, simple or busy, is drawn in exactly this long (2 s to 10 min); its
  speed is set to fit. Then it stays for a while and fades out.
- **Line thickness** and **Glow**; colours (six sets, a different one each time, or one colour); lines can fade
  as they go; **Show the gears** draws the mechanism; background see-through or black; any size.
- **Next pattern now** button.

Patterns drawn in one design with set colours look the same every time; anything set to random is new each
time. Every picture here was drawn by the source itself.

The maths: every design is a sum of spinning arrows (complex numbers), and each step is a single complex
multiply per arrow, so drawing needs no sine or cosine at all.

## Dot Image looks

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

> **Had Dot Image 0.2.0 or older?** Delete its `dotimage-obs` folder (or `dotimage-obs.plugin`) from the
> plugins folder first. Dot and Motion contains the same Dot Image filter, and two copies would clash.

Download the file for your system from the
[latest release](https://github.com/Bobbersonxd/obs-dot-and-motion/releases/latest), then:

<details open>
<summary><b>Windows</b></summary>

**Installer (easiest):** close OBS, run `dot-and-motion-…-windows-x64-installer.exe`, then start OBS.
It installs into `C:\ProgramData\obs-studio\plugins\dot-and-motion`, and you can remove it again in
*Settings > Apps*. Windows may show a "Windows protected your PC" warning because the installer isn't signed:
click *More info*, then *Run anyway*.

**Or by hand, from the zip:**

1. Unzip `dot-and-motion-…-windows-x64.zip`.
2. Move the `dot-and-motion` folder into `C:\ProgramData\obs-studio\plugins`
   (create the `plugins` folder if it isn't there).
   You should end up with `C:\ProgramData\obs-studio\plugins\dot-and-motion\bin\64bit\dot-and-motion.dll`.
3. Restart OBS.

</details>

<details open>
<summary><b>macOS</b> (Apple silicon and Intel)</summary>

1. Unzip `dot-and-motion-…-macos-universal.zip`.
2. Move `dot-and-motion.plugin` into `~/Library/Application Support/obs-studio/plugins`
   (in Finder: Go > Go to Folder…, paste that path; create `plugins` if it isn't there).
3. The plugin isn't signed by Apple, so macOS may block it ("unidentified developer", or the filters simply
   don't appear). If OBS doesn't list the Dot and Motion filters, run this once in Terminal, then restart OBS:

   ```bash
   xattr -dr com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/dot-and-motion.plugin
   ```

</details>

<details open>
<summary><b>Linux</b></summary>

1. Unpack it into your OBS plugins folder:

   ```bash
   mkdir -p ~/.config/obs-studio/plugins
   tar -xzf dot-and-motion-*-linux-x86_64.tar.gz -C ~/.config/obs-studio/plugins
   ```

   You should now have `~/.config/obs-studio/plugins/dot-and-motion/bin/64bit/dot-and-motion.so`.
2. Restart OBS.

Flatpak OBS: use `~/.var/app/com.obsproject.Studio/config/obs-studio/plugins` instead (not tested yet;
please open an issue and say if it works).

</details>

Needs OBS 31 or newer on Windows and macOS, OBS 30 or newer on Linux.

## Use it

1. In **Sources**, right-click the thing you want in dots (your webcam, say) and choose **Filters**.
   To turn a whole scene into dots, right-click the scene in **Scenes** instead.
2. Under **Effect Filters** (the lower list), click **+** and pick one of the filters above.
3. Change the settings on the right; the preview updates as you go. Add more filters the same way and drag
   them to change the order: each works on what the ones above it made.

> The filter needs a picture to work on. If you see nothing, check that the source itself shows something
> with the filter switched off (the eye icon in the Filters window).

### Dot Image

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

### Motion Trail

Move about: only what moves shows, then fades.

| Setting | What it does |
|---|---|
| Only what moves | On: still parts are see-through. Off: the whole picture shows and movement just glows. |
| How slowly movement fades | About how long something that moved stays on screen, in seconds. |
| How easily movement is noticed | Higher catches small movements; too high and a dim camera's grain starts to count. |
| Movement brightens | How much brighter moving parts are drawn. |
| Show the movement as | The picture's own colours, or plain white (handy as a mask). |
| Colours | From the picture, one colour of your choice, or a palette: Thermal, Neon, Duotone, Terminal, Matrix, Amber. |
| Colour by | *Age of the movement*: fresh movement is the palette's brightest colour and the trail fades down through it. *Brightness*: brighter parts of the picture take the brighter colours. |
| Ignore sudden light changes | On (the default): when most of the picture changes at once (a light switched on, the camera adjusting its exposure) it is not counted as movement. Also in Motion Reveal, Strobe Poses, Heat Map and Pushable Dots. |
| Fade far from the movement first | Movement fades slowly where the action is and quickly far away from it, so the trail gathers around you. Also in Motion Reveal. |

### Glow

| Setting | What it does |
|---|---|
| Strength | How bright the glow is. |
| Size | How far it spreads, in pixels. |
| Only parts brighter than | Lower makes more of the picture glow. |
| Tint | Multiplies the glow's colour; white keeps the picture's own. |

### Echo

| Setting | What it does |
|---|---|
| How long echoes last | Seconds until a copy has faded. |
| Echoes grow / turn | Per second: grow makes a tunnel, a negative value shrinks into the middle. |
| Echoes drift towards, Drift speed | A direction (0 right, 90 up) and a speed, for streaks. |
| Echoes go | *Over the picture*: the brighter wins (for a full camera picture). *Behind the picture*: only shows where it is see-through (best after Motion Trail). |

### Outline

| Setting | What it does |
|---|---|
| Thickness | How thick the lines are. |
| How faint an edge still counts | Higher draws more, fainter lines. |
| Colours | One colour, Rainbow (by the edge's direction), or a palette. |
| Behind the lines | Nothing (see-through), the picture, or the picture darkened. |

### Colour Map

| Setting | What it does |
|---|---|
| Colours | A palette, or one colour; dark parts take the dark end. |
| How much | Mixes the palette with the picture's own colours. |
| Contrast, Reverse | Stretch the brightness first; reverse the palette. |

### Motion Reveal

Put it on the source to reveal (a picture, a video, a scene), then pick the source whose movement to use
(your webcam) in *Show this only where this moves*. *Fade* and *Sensitivity* work as in Motion Trail;
*The other way round* shows it where things keep still instead. The source you pick is switched on while
Motion Reveal is in use, even if it is in no scene.

### Strobe Poses

| Setting | What it does |
|---|---|
| A new pose every | How often what is moving gets frozen, in seconds. Small = a smooth smear, large = separate poses. |
| Poses fade over | How long a frozen pose stays. |
| How easily movement is noticed, Ignore sudden light changes | As in Motion Trail. |
| Pose colours | The picture's own, one colour, or a palette (older poses take the darker colours). |
| Behind the poses | The picture, the picture darkened, or nothing (see-through, for stacking). |

### Heat Map

| Setting | What it does |
|---|---|
| Movement for full heat | How many seconds of movement in one place make it fully hot. |
| Cools down over | How long a hot place takes to go cold again (up to half an hour). |
| Colours, How much | The palette for the heat (Thermal by default) and how strongly it shows. |
| Show | Over the picture, or the heat alone (see-through elsewhere, for stacking). |
| Clear the heat | Starts cold again. Switching scenes keeps the heat. |

### Pushable Dots

| Setting | What it does |
|---|---|
| Dot spacing, Dot size, Brighter dots are bigger, Dot shape | As in Dot Image (every shape, text art included). |
| How hard movement pushes | 0 = still dots; higher pushes them further (at most 2.5 dots from home). |
| Dots drift back over | About how long a pushed dot takes to settle back into place. |
| Colours, Between the dots | The picture's own colours, one colour or a palette; black or see-through between them. |

Each dot keeps the colour of its home, so pushed dots look like sand being moved aside.

### Flying Dots

| Setting | What it does |
|---|---|
| Style | *Flow*: where something starts moving, a dot flies over from a nearby dot that is fading, so the dots follow the movement around. *Gather*: the still picture is made of dots too, and movement pulls the nearest ones away from it. *Take*: as Gather, but the dots furthest from the movement go first, so they stream in from the edges. *Takes and gives back*: as Take, and each dot flies home to its place in the picture when it fades. |
| The picture fills back in after | Gather and Take: how long an emptied place waits before its dot comes back (0 = never). |
| Dot spacing, Dot size, Brighter dots are bigger, Dot shape | As in Dot Image. |
| Fade | How long a dot stays lit after the movement under it stops. |
| How far a dot may fly | In dots. Further makes longer, more dramatic flights; with nothing in reach, a dot just appears. |
| Flight time | 1 = about half a second for a short hop up to 1.6 s for the longest; 2 = twice as slow. |
| Colours, Between the dots | The picture's own colours, one colour or a palette; see-through, black, or the picture darkened behind. |

### Smoke

| Setting | What it does |
|---|---|
| How much smoke movement gives off | 0 = none; higher makes thick smoke. |
| Smoke fades over | Seconds. |
| Rises at | Pixels per second; negative sinks. |
| Swirls at, Size of the swirls | How fast and how big the curls are. |
| Colours | The picture's own colours, one colour, or a palette (by how thick the smoke is). |
| Show | Over the picture, or the smoke alone (see-through elsewhere). |

### Sparks

| Setting | What it does |
|---|---|
| How many sparks | 0 = none; higher throws more from every moving part. |
| Thrown at | How fast they fly off, in pixels per second. |
| Falling | Pull downwards; negative makes them rise like embers. |
| Burn for, Spark size | How long each lasts (it shrinks and cools meanwhile) and how thick it is. |
| Colours | Thermal by default (white-hot, cooling through orange to red); the picture's own colours, one colour, or another palette. |
| Behind the sparks | The picture, the picture darkened, or nothing (see-through, for stacking). |
| Bursts with the Trigger | With a [Trigger](#trigger) filter on the same source: more sparks while it is set off, and a burst from all over the picture on every beat of its sound. For sparks on the beat, tick the Trigger's *Only the bass* and *Strength follows the loudness*. 0: the Trigger makes no difference. |

### Sound Pulse

Put it on what should pulse (a camera, a scene, a Dot Image source), then tick what to listen to. Tick one to use
it alone, or several to mix them; at each moment the loudest of them drives the pulse.

| Setting | What it does |
|---|---|
| Listen to desktop audio | Everything your computer plays (OBS's *Desktop Audio* devices, set in *Settings > Audio*). |
| Listen to the microphone | Your voice (OBS's *Mic/Aux* devices). |
| Which microphone | Every microphone set up in OBS (*Settings > Audio*), or just one of them. A microphone added as its own source (*Audio Input Capture*) is in the other-source list. |
| Listen to Discord (voice chat) | Windows only: the people you talk to on Discord, captured from the Discord app on its own (like OBS's *Application Audio Capture*). Discord must be running. |
| Listen to another source | Any other source with sound, such as a music player or a video. It has to be playing (in a scene). |
| Only the bass | On: follows the beat (kick drums, bass). Off: any sound, speech included. |
| Sensitivity | Raise it if quiet sound barely moves it. |
| Falls back over | How quickly it settles after each hit. |
| Swells by, Brightens by | How much bigger and brighter the picture gets on a hit. |
| Colour flash, Ring around the edges, Flash and ring colour | A wash of colour, and a glowing ring at the edges, on each hit. |

### Beat Pop

Put it on a camera or a scene and play some music.

| Setting | What it does |
|---|---|
| Picture to pop | A picture of your own (PNG, GIF, ...). Leave it empty for shapes. |
| Shape | Circle, star, heart and so on. |
| Colours | Random bright colours, the rainbow in turn, a ready-made mix (pastel, neon, warm, cool), a mix of two to four colours of your own, or one colour. |
| Drawn, Outline thickness | Filled in, as outlines, or some of each. |
| How many on each beat, Size, Each lasts | The number of pops per beat, how big, and how long before each has faded. |
| Drifts up at | How fast they float up while fading (negative: they sink). |
| Where | Anywhere, around the edges (keeps your face clear), or near the middle. |
| Desktop audio, microphone, Discord, another source, Only the bass, Sensitivity | What it listens to, as in Sound Pulse. Out of the box: the bass of whatever the computer plays. |

### Censor

| Setting | What it does |
|---|---|
| Hide it behind | Big pixels, a blur, a bar, or a bar with a word on it. |
| What to hide | A box you place (across, down, width, height; tick *Oval* for a round one), wherever things move, or the whole picture. It cannot follow a face by itself. |
| Pixel size, Blur by | How coarse the pixels are, and how strong the blur. |
| Bar colour, The word, Word colour | For the bar. The word is "CENSORED" unless you type another (letters, numbers and a few signs); it is fitted to the box. |
| Sensitivity, Stays hidden after the movement for | For *wherever things move*, as in Motion Trail. |

Ticked in the list of a [Trigger](#trigger) set off by sound, the censor comes on while there is sound: a bar
over your mouth when you shout, or a whole-picture "BE RIGHT BACK" that shows on cue (Trigger: *The other way
round* to show it while you are quiet).

### Trigger

The **Trigger** filter makes things appear on cue. On its own it shows nothing: it listens (and watches), and
other things follow it.

1. Add **Trigger** to a source and pick what sets it off: *Sound*, *Movement*, *Sound or movement*, or
   *Sound and movement together*.
2. In the Trigger's settings, under **What follows this Trigger**, tick the other Dot and Motion filters on the
   source that should follow it. A ticked filter's effect
   now shows only while the Trigger is set off; the rest of the time the picture looks as if the filter were
   switched off. With movement in the rule, the effect shows only *where* things move.

One Trigger serves every filter on its source, so the sound is set up once. That list is the only place that says
what a Trigger controls: a filter that is not ticked there, or on a source with no Trigger, works as it always did.

| Setting | What it does |
|---|---|
| Set off by | Sound, movement, either one, or both together (where things move while there is sound). |
| What follows this Trigger | The one list of what the Trigger controls, each with a tick box. *This whole source*: the entire source, with every filter on it, is hidden until the Trigger is set off (a picture that appears when you talk, a logo that shows on the beat). Below it, every other Dot and Motion filter on the source: a ticked one shows its effect only while the Trigger is set off. With two Triggers on one source, a filter follows the one it is ticked under (sound for one effect, movement for another). The list is made when the settings open: after adding a filter, click the Trigger again. |
| Appears as | A fade, growing dots, or a circle opening from the middle. |
| The other way round | Hides when set off instead (a "be right back" picture that goes away when you talk). |
| Desktop audio, microphone, which microphone, Discord, another source, Only the bass | What it listens to, as in Sound Pulse. Out of the box: the microphone. |
| Sound sensitivity | Raise it if your voice doesn't set it off; lower it if background noise does. |
| Strength follows the loudness | Off: it is on or off, with the fades below. On: louder shows more, beat by beat. |
| Fades in over, Stays on after the sound stops for, Fades out over | The timing. A longer stay keeps it on through the gaps between words. |
| Movement sensitivity, Moved places stay for, Ignore sudden light changes | As in Motion Trail. |

### Talking Avatar

A source, not a filter: **Sources → + → Talking Avatar**. Give it two pictures (PNGs with see-through
backgrounds work best; animated GIFs play), and it swaps them as you talk.

| Setting | What it does |
|---|---|
| Picture when quiet, Picture when talking | The two pictures. With only one, that one is used for both. |
| Desktop audio, microphone, Discord, another source, Only the bass, Sensitivity | What it listens to. Out of the box: the microphone. Tick Discord instead for a friend's avatar (Windows). |
| Keeps talking after the sound stops for | Stops it flickering in the gaps between words. |
| Changes over | How quickly one picture fades into the other. |
| Bounces when talking by | How far it hops up with each bit of sound. |
| Darker when quiet by | Dims the quiet picture. |

### Spiro Patterns

A source, not a filter: **Sources → + → Spiro Patterns**. It draws on a see-through background, so put it
above the sources it should cover, and size it like any other source.

| Setting | What it does |
|---|---|
| Pattern | *Random*: a new design with new settings every time. Or one design: Spirograph (gear inside a ring), Outer Gear (gear around a ring), Harmonograph (swinging pendulums), Lissajous (two waves), Rose (petals), Epicycles (circles on circles). |
| (the design's own sliders) | Shown when one design is picked. Spirograph: gear teeth, ring teeth, pen hole (the ratio of the teeth decides how many loops). Harmonograph: the two swings and how out of tune they are. Lissajous: the two waves and a slow drift. Rose: petals *n*, divider *d* (r = c + cos(n/d · θ)), bloom *c*. Epicycles: symmetry, how many circles, how much smaller each one is. |
| New random settings every time | With one design picked: keep the design, change its settings each time. |
| Each pattern takes | How long each pattern takes to draw, 2 s to 10 minutes. Busy patterns are drawn faster, simple ones slower, so every one finishes on time. |
| Then stays for, Then fades out over | What happens once it is drawn, before the next one starts. |
| Lines fade after | 0: lines stay until the pattern ends. Otherwise each bit of line fades out after about this long, so only the newest part shows. |
| Line thickness, Glow | How thick the line is, in pixels, and how much soft light is around it. |
| Colours | Aurora, Ember, Ice, Neon, Rainbow or Gold, a different set every time, or one colour. The colours run along the line as it is drawn. |
| Show the gears | Draws the ring and gear, the circles, or the pendulums, and the pen, on top. They are not kept in the drawing. |
| Background | See-through or black. |
| Width, Height | The source's size in pixels. The pattern fits inside it. |
| Next pattern now | Starts the next pattern straight away. |

### Only people (with Background Removal)

To make the motion filters react only to people and not, say, a curtain or a screen behind you, put the free
[Background Removal](https://github.com/royshil/obs-backgroundremoval) plugin's filter **first** on your
camera, then the Dot and Motion filters after it. The removed background is see-through, and see-through
areas never count as movement, so trails, poses, smoke and flying dots come only from you.

### Dot Transition

Add it like any transition: **Scene Transitions** (the panel under the scenes) → **+** → *Dot Transition*.
The duration is set there too; about 2 seconds suits it.

| Setting | What it does |
|---|---|
| How the dots change over | *Rain*: the new scene's dots fall in from the top, column by column, and the old dots pop as they land. *Pop*: dot by dot, at random. *Ripple*: out from the middle. *Sweep*: left to right. |
| Dot spacing, Dot size | As in Dot Image. |

### Tips

- **Shapes need room.** Stars, rings and text art read best with a spacing of 14 or more.
- **Dots over your normal camera**: set *Between the dots* to see-through, then put the dotted source above
  a second copy of the camera, or above a background.
- **Only dots, no background**: set *Between the dots* to green and add OBS's *Chroma Key* filter after
  Dot Image.
- **Your photos as dots**: add OBS's own *Image Slide Show* source, point it at a folder of pictures (it has
  its own settings for how long each picture stays and how it changes), then add Dot Image to it.
- **Whole-scene looks**: putting the filter on a scene restyles everything in it at once, overlays included.
- **Dots only where you move**: Motion Trail, then Dot Image with *Between the dots* see-through.
- **A ghost over your normal camera**: put a second copy of the camera underneath the Motion Trail one.
- *Ignore sudden light changes* catches most flashes from a camera that adjusts its own brightness; if a
  slow drift still shows up, lock the exposure in the camera's settings.

## Build from source

**Linux**: you need CMake, a C compiler and OBS's development files (`libobs-dev` on Debian and Ubuntu;
included in the `obs-studio` package on Arch).

```bash
git clone https://github.com/Bobbersonxd/obs-dot-and-motion.git
cd obs-dot-and-motion
./install.sh
```

`install.sh` builds the plugin and copies it into `~/.config/obs-studio/plugins/dot-and-motion`.
Set `OBS_PLUGINS` to install somewhere else.

**Windows** (Visual Studio 2022) and **macOS** (Xcode 16): the build uses
[OBS's plugin template](https://github.com/obsproject/obs-plugintemplate) setup, which downloads the OBS
sources and dependencies named in `buildspec.json` for you:

```bash
cmake --preset windows-x64      # or: cmake --preset macos
cmake --build build_x64 --config Release      # or: build_macos
```

Every check is in one script, [`test/checks.sh`](test/checks.sh), which draws with every filter without a
window or sound and fails if a result is wrong. Every push is built and checked on all three systems by GitHub Actions (on Windows the installer is also built
with [Inno Setup](https://jrsoftware.org/isinfo.php), from [`installer/windows.iss`](installer/windows.iss), and
test-installed): the filters are loaded into a real
copy of OBS and have to draw (Direct3D 11 on Windows, OpenGL on macOS and Linux). Motion Trail and Motion
Reveal, Strobe Poses and Heat Map must leave still parts see-through on `test/moving.mp4`; the other filters
must really change their picture; Dot Transition, stopped halfway in each style, must look like neither scene;
every Spiro Patterns design must draw, and a pattern set to take 2.5 s must be finished, and stay unchanged,
after it.

### How it works

Each filter is one C file in [`src/`](src) and one effect file in [`data/`](data); they share the palettes
([`data/mt-palettes.effect`](data/mt-palettes.effect)) and helpers ([`src/common.c`](src/common.c)).
The motion filters keep a per-pixel memory on the graphics card (half-float, two textures used in turns) of
how much each pixel moved, fading slowly. A small copy of what changed is averaged down to one pixel each
frame, which tells how much of the picture changed at once (for *Ignore sudden light changes*) and where the
movement's middle is (for the far-first fade), without the picture ever leaving the graphics card.
Pushable Dots keeps one pixel per dot (its offset and speed) and moves it like a spring each frame.
Flying Dots reads a small picture (one pixel per dot: colour and movement) back from the graphics card a frame
later, decides on the CPU which dot flies where, and draws the dots as squares with their shape cut out.
Smoke moves last frame's smoke along a slowly changing swirl (the curl of moving noise) and adds the new.
Spiro Patterns ([`src/spiro.c`](src/spiro.c)) works out the pen on the CPU: each design is a sum of rotating
complex numbers, and one step is one complex multiply per number (the rotations are worked out once per
pattern), so the loop has no sine or cosine. How many steps a pattern needs is known from the gear ratio, so
the speed is set to make it finish on time. Each frame's new stretch of line goes to the graphics card as
round-ended strokes with a soft halo ([`data/spiro.effect`](data/spiro.effect)), drawn into a canvas that is
kept from frame to frame (half floats, two textures in turns) and blended by taking the brighter colour, so
lines crossing themselves do not pile up into white.
Sound Pulse, Beat Pop, the Trigger and the Talking Avatar share one listener ([`src/listen.c`](src/listen.c)).
A filter that follows the Trigger draws its effect into a buffer and mixes it with the picture it started from
by how far the Trigger is set off ([`data/trigger.effect`](data/trigger.effect)); with the box unticked that
code is never reached.

Dot Image's look is one OBS effect file, [`data/dotimage.effect`](data/dotimage.effect). For each pixel the
shader works out which dot cell it is in, averages the picture under that cell, then decides whether the
pixel is inside the dot's shape at the size that brightness asks for. The C side
([`src/dotimage-filter.c`](src/dotimage-filter.c)) only registers the filter, builds the settings panel and
hands the values to the shader.

Adding a shape or palette means one more branch in `shape_d` or `palette` in the effect file, plus one line
in the list in the C file. Pull requests welcome.

## Roadmap

- Signed macOS build, so no Terminal step is needed
- Presets you can save and switch with a hotkey
- People-aware effects (dots only on you), brought over from the Dot Image desktop app
- Animated transitions between looks

Ideas welcome: open an issue with the *Idea for a look* template.

## Credits

Portraits used in the pictures above, all public domain: Abraham Lincoln by Alexander Gardner (1863),
Mark Twain by A. F. Bradley (1907), Thomas Edison by Louis Bachrach (c. 1922), Neil Armstrong by NASA (1969),
all via Wikimedia Commons. NASA does not endorse this project.

## Licence

[MIT](LICENSE). OBS Studio itself is GPL-2.0; a compiled copy of this plugin is loaded into OBS and used
under OBS's licence terms.
