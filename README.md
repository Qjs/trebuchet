# Trebuchet

Drive a physics-simulated trebuchet across a procedurally generated island
(libmapgenq) and knock down the castle (Box3D). Win -> next island.

**Play in your browser: https://qjs.github.io/trebuchet/**

## Setup

```sh
git submodule update --init external/libmapgenq external/box3d external/cimgui external/cimplot external/Unity
git -C external/cimgui submodule update --init imgui
git -C external/cimplot submodule update --init implot
```

(Do not init libmapgenq's own submodules; they are only needed for its demos.)

## Native build (Linux, needs SDL3 + OpenGL 3.3)

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/trebuchet [seed]
```

## Web build (Emscripten, WebGL2)

```sh
source ~/tools/emsdk/emsdk_env.sh
emcmake cmake -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web -j
(cd build-web && python -m http.server 8080)   # open /trebuchet.html
```

Every push to `main` rebuilds the web version and publishes it to GitHub
Pages (`.github/workflows/pages.yml`).

## Controls

| Input | Driving | Aiming |
|-------|---------|--------|
| W/S | throttle | launch elevation (W raises the arc) |
| A/D | steer | rotate rig |
| X | brace (legs down) -> aim | unbrace (legs up) -> drive |
| Space (or LMB) hold/release | - | charge / fire |
| RMB drag, wheel | orbit, zoom | orbit, zoom |
| E | pick up nearby stone / open cache | pick up nearby stone / open cache |
| Q | - | next stone in cargo |
| R | rescue: rig back upright at spawn | rescue |
| G | show / hide the shot graph | show / hide the shot graph |
| Esc | pause menu | pause menu |
| F1 | debug panel | |

After a win, R opens the workshop; after a defeat, R starts a new run.
In the workshop, click to buy or remove upgrades and press Enter (or Sail) to
go to the next island.

## Menu, campaign and endless

The game opens on the main menu. **New Campaign** is 12 islands to a victory
screen, after which you can keep going as endless; **Endless** has no finish.
**Range** is a sandbox proving ground: a flat field with knockable marker
slabs every 50 m out to 500 m, a braced trebuchet with unlimited stones (Q/E
or the slider set the mass), any upgrade levels you like, and each shot's
distance to its first impact (last and best). R resets the field. Nothing on
the range affects your runs. Esc pauses (Resume, Options, Abandon run or
Leave range, Quit). Options (controls, display,
audio volumes) and your bests are saved: natively in the SDL pref dir
(`~/.local/share/QED Laboratory/Trebuchet/trebuchet.cfg` on Linux), in
`localStorage` on the web.

## Sound

Sound effects are synthesized live, with no sample files (`src/audio/`).
The wheels rumble and crunch louder and brighter with speed, thud over
bumps, and fall silent when braced or airborne. The arm creaks while holding
a stone (heavier stones strain more), groans through the throw and creaks as
it winches back. Master and effects volume are in Options. On the web, sound
starts after your first click or key press. The numbers are in
`src/audio/sfx_tuning.h`.

## Runs and the workshop

Each run is a chain of islands. Clearing an island pays Scrap (to spend) and
score (to brag about); losing one ends the run. Ramming the keep over with the
trebuchet still clears the island but pays nothing: a topple within 8 s of
the rig touching the castle counts as a ram. Hidden caches off the direct
route pay extra. In the workshop, Scrap buys upgrade levels one at a time,
each dearer than the last: counterweight, arm, gearing, wheels, ammo slots,
lens and a reinforced chassis. They change the rig's real physics and are
limited by an equipment mass budget (8 units, raised by the chassis track).

Every island the castle grows a tier, and it gets more outlandish each time.
The run's castle genome sprouts 2 to 5 showy parts per island: arms and arms
branching off arms, counterweights, swinging pendulums and pendulum chains,
legs, extra stories, and bridges hinged to loose turrets. The front wall
gains a course or two each island, up to 12 (about 18 m). Then the keep is
strengthened (heavier crown or shaft, wider keep, plinth, buttresses) until it
reaches the tier's target difficulty, and rewards scale with the tier. You
still win by toppling the keep: turrets, bridges and walls are there to look
at and get in the way. The workshop previews what the next castle adds.

All prices, rewards, upgrade effects and castle growth are X-macro tables in
`src/world/run_tuning.h`: edit and rebuild to retune.

## Dev

`TREB_CAPTURE=<file.ppm> ./build/trebuchet` captures frame 90 to a PPM file
and exits (useful for headless checks). Not available in the web build.

## Layout

- `src/core`, `src/physics`, `src/world`, `src/audio`: `treb_core`, headless and unit-tested
- `src/render`, `src/platform`, `src/ui`, `src/app.c`: game executable
- `docs/superpowers/specs`, `docs/superpowers/plans`: design and plan

## License

MIT. See [LICENSE](LICENSE). Bundled libraries in `external/` keep their own licenses (all MIT).
