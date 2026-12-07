# Fotosynth

A music-reactive visualizer plugin for macOS (VST3, Audio Unit and standalone app),
developed in this fork of Signalizer. It draws with a native Metal renderer and
passes audio through untouched.

Fotosynth is free software under the GNU General Public License, version 3 or
later, like the rest of this repository. It is built on JUCE (AGPLv3).

## Status

Seventy-nine scenes so far, all drawn through the shared symmetry, trails and
bloom pipeline in thirty-two palettes (in six families: Cool, Warm, Neon, Earth, Soft, Mono). The Scene and Preset menus open onto groups
first (Flow, Geometry, Tunnels, Hypnotic, Striped worlds, Light, Fractals,
Fractal architecture, After Escher, Forms in motion, Landscapes, Cosmos,
Classics, Signal), and each group onto its own scenes or presets:

- **Drift** - folding, domain-warped smoke
- **Monolith** - a folded crystal structure the camera circles; accents regrow it
- **Conduit** - an endless tunnel of lit rings; kicks send light down it
- **Resonance** - sand gathering on a vibrating plate; accents change the figure
- **Spectra** - the sound itself: a spectrum with peak hold, the waveform, and a stereo vectorscope
- **Murmuration** - a swarm of 200,000 points that gathers into shapes; accents change the shape
- **Curtain** - hanging sheets of light; the bass lifts them, the highs set them shimmering
- **Facet** - panes of coloured glass; accents re-colour them, kicks flare the lit ones
- **Dunes** - a flight over rolling ground drawn in contour lines; the bass raises it
- **Corolla** - rings of petals, one inside another; accents change the petal count
- **Molten** - blobs of liquid that merge and part
- **Slick** - colours folding over each other like oil on water
- **Vortex** - spiral arms winding down a tunnel; kicks send a ring of light out along it
- **Warp** - a chequerboard that swells and pinches; the bass deepens the bulges
- **Hive** - hexagonal cells lighting up in travelling waves; kicks light a spreading ring
- **Labyrinth** - interlocking arcs with light running along them; accents redraw the maze
- **Horizon** - a glowing grid running to a striped sun between mountains
- **Mandelbrot** - a slow dive into the seahorse valley and back
- **Julia** - a Julia set whose constant keeps moving, so it never stops changing shape
- **Burning Ship** - from the whole fleet down to one small ship
- **Newton** - the basins of Newton's method for z^n = 1, their borders swirling
- **Magnet** - Julia sets of the magnet fractal's rule
- **Multibrot** - the Mandelbrot set growing extra lobes as its power rises
- **Mandelbulb** - the bulb, turning, its power drifting
- **Mandelbox** - the box, seen from outside; accents ease it to another scale
- **Sponge** - a flight down the shaft of a Menger sponge whose holes breathe
- **Pyramid** - a Sierpinski pyramid that regrows as the space between folds turns
- **Gates** - a flight through one Sierpinski carpet after another
- **Gallery** - after Escher's Print Gallery: a picture that contains itself, spiralling inward
- **Limit** - after the Circle Limit prints: a tiling of the hyperbolic plane
- **Tessellate** - after Metamorphosis: squares that turn into interlocking creatures
- **Cosmos** - a flight through a web of glowing knots and filaments, 180,000 points
- **Galaxy** - coiling arms of stars streaming past, 120,000 points
- **Bullseye**, **Whirlpool**, **Scales**, **Serpent**, **Romanesco** - the striped worlds: a tunnel packed
  with forms in bold bands of two colours and black (ringed domes, spinning spirals, overlapping
  scales, woven bodies, spiralling cones)
- **Seal** - turning seals of interlocking circles, after the Flower of Life
- **Radiance** - a slow approach toward a source of light, through shafts and halos
- **Nave** - an endless hall of pointed arches over a mirror floor
- **Moire** - two sets of fine rings sliding across each other, raising broad fringes
- **Slitscan** - four walls of streaming colour meeting at a vanishing point
- **Wormhole** - a tube of light that snakes away ahead
- **Prism** - nested rings of glowing polygons twisting against each other
- **Lattice** - a flight through crosses built of smaller crosses
- **Dust** - cubes scattered into clusters of clusters, drifting apart and gathering
- **Spirograph** - looping curves that slowly redraw themselves, 150,000 points
- **Starfield** - the classic: stars drifting past
- **Horns**, **Tidal**, **Shapeshifter**, **Budding**, **Living**, **Toadstool**, **Anemone** - seven
  more striped worlds: curling horns, domes that rise into peaks, forms melting between dome and
  star, domes crowned with circling smaller ones, bullseyes that merge and part, ringed caps on
  striped stalks, and swaying tentacles
- **Hall**, **Reef**, **Snowflake**, **Pipeworks**, **Arcade** - more fractal architecture: pyramids
  reaching in from every wall, cubes budding cubes, a Koch snowflake vault, a Hilbert curve pipe
  with light running along it, and forking trees that knit a vault
- **Cubes**, **Crystal**, **Grove**, **Polymorph** - solid forms in motion: tumbling cubes, a throat
  of crystal shards, ranks of slabs rising in waves, solids melting between diamond, ball and cube
- **Rings**, **Ribbons**, **Helix**, **Blooms**, **Jellyfish** - forms drawn in points: gyroscope
  hoops, silk bands, a double helix, dandelion heads, pulsing jellyfish
- **Pipe Dream**, **Fireworks**, **Embers**, **Glyphs**, **Mystify**, **Bubbles**, **Aquarium** - the
  screensaver classics
- **Lotus** - great flowers of light that open ring by ring
- **Kaleido** - a tunnel whose walls are a slowly morphing fractal

Presets: ten built-in looks, plus your own, saved as small files in
`~/Library/Application Support/Fotosynth/Presets`.

Flash guard (on by default): the picture can flash at most three times a
second, however fast the kicks come. It lowers the risk for photosensitive
viewers; it is not a guarantee, and it does not measure the picture on screen.

Randomize picks a fresh scene, palette and settings; Back returns to the look
before it. Output opens a separate window with the picture only, for a second
screen, which keeps running when the plugin window is closed.

Record writes the picture and the sound to an MP4 (H.264, AAC) in
`~/Movies/Fotosynth`. The settings strip sets its size (1080p, 1440p or 4K on
the longer side), frame rate (60 or 30) and quality, and shows the resulting
bit rate and size on disk. A take keeps
running with the plugin window closed.

Export with bounce (in the settings strip, plugin only) writes a video while
the host bounces the song offline. Arm it, then bounce: Fotosynth counts the
bounce's samples and draws one picture for each frame's worth of audio, so
every frame is there at full size and sound and picture line up exactly, on
any computer and at any bounce speed. The file goes to `~/Movies/Fotosynth`
with the same size, frame rate and quality settings as a recording.

Auto-change moves to a new look every half bar, bar, 4, 8 or 16 bars: the
next preset, a shuffled preset, or a randomized look. With Keep scene on it
stays in the scene now showing, moving between that scene's presets or
randomizing only the palette and settings. It changes on the beat while the
host plays and keeps time by the clock otherwise. A change of scene or
symmetry dissolves over a little under a second.

Frame sets the picture's shape whatever window it is shown in: Window (fills
it), 16:9, 9:16, 4:3, 1:1, 4:5, 2.39:1, or Custom with any width:height.

Host parameters: Frame, Scene, React, Chaos, Trails, Heat, Brightness, Symmetry,
Vignette, Palette, Flash Guard. The words at the right of the status line show or hide the
controls, settings and analysis strips.

## Build and install on a Mac

Needs Xcode's command line tools and CMake (`brew install cmake`).

```bash
Fotosynth/scripts/build-mac.sh --install
```

This builds a universal binary, signs it, installs the app, VST3 and Audio Unit
for the current user, and runs `auval`. Add `--native` for a faster build that
only targets this Mac's processor.

## Layout

- `CMakeLists.txt` - the build; uses the JUCE submodule in `../External/juce`
- `Source/PluginProcessor.*` - audio side: publishes a lock-free snapshot for the picture
- `Source/PluginEditor.*` - the window: hosts the Metal view and the status line
- `Source/Analysis/Analyzer.*` - band envelopes and kick detection; plain C++, tested in `Tests/`
- `Source/Analysis/Spectrum.*` - the spectrum and recent waveform, for scenes that draw the sound
- `Source/Presets/PresetManager.*` - built-in and user presets
- `Source/Render/FlashGuard.h` - limits how often the picture can flash; tested in `Tests/`
- `Source/Recording/Recorder.*` - writes the MP4; `AudioTap.h` carries audio to it without locks;
  `RecordingSettings.h` holds the size, frame rate and bit-rate choices;
  `BounceExport.*` draws and writes a file sample by sample during an offline bounce
- `Source/UI/Look.*` - the colours and the drawing of sliders, menus, buttons and switches
- `Source/Parameters.*` - host parameters (string IDs; never rename a shipped one)
- `Source/Render/Renderer.*` - the Metal renderer: owns the picture, tied to no window
- `Source/Render/VisualEngine.*` - the renderer plus its views and the output window, behind a plain C++ interface
- `Source/Render/Frames.h` - the frame shapes
- `Source/Render/FrameInputs.h` - what the renderer is told each frame
- `Source/Render/Shaders.h` - the shader source, one function per pass
- `Source/Render/Scenes.h` - the list of scenes
- `Source/Render/Palettes.h` - the colour palettes
- `Tools/preview/` - renders the shaders in a browser (WebGL), to check the look without a Mac
- `scripts/build-mac.sh` - build, sign, install and validate

## To check later

- The free-space check added in 0.13.3 has not been tried against a nearly
  full disk. With little space free, Record and Export with bounce should
  refuse to start and say "the disk is nearly full". If the disk fills during
  a take, the message should read "Export failed" or "Recording failed" with
  the reason, and `~/Movies/Fotosynth/Fotosynth export log.txt` should show it.
- The kick detector changed in 0.14.0 to find kicks under a loud sustained
  sub bass. It has only been measured on made-up signals. Play a track with
  a heavy held 808 or sub and watch the kick lamp in the analysis strip: it
  should follow the kicks without dropping out or stuttering.
