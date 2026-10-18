# Trebuchet

Drive a physics-simulated trebuchet across a procedurally generated island
(libmapgenq) and knock down the castle (Box3D). Win -> next island.

## Setup

```sh
git submodule update --init external/libmapgenq external/box3d external/cimgui external/Unity
git -C external/cimgui submodule update --init imgui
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

## Controls

| Input | Driving | Aiming |
|-------|---------|--------|
| W/S | throttle | launch elevation (W raises the arc) |
| A/D | steer | rotate rig |
| X | brace (legs down) -> aim | unbrace (legs up) -> drive |
| Space (or LMB) hold/release | - | charge / fire |
| RMB drag, wheel | orbit, zoom | orbit, zoom |
| E | pick up nearby stone | pick up nearby stone |
| Q | - | next stone in cargo |
| R | restart island (next island when won) | restart island |
| F1 | debug panel | |

## Dev

`TREB_CAPTURE=<file.ppm> ./build/trebuchet` captures frame 90 to a PPM file
and exits (useful for headless checks). Not available in the web build.

## Layout

- `src/core`, `src/physics`, `src/world`: `treb_core`, headless and unit-tested
- `src/render`, `src/platform`, `src/ui`, `src/app.c`: game executable
- `docs/superpowers/specs`, `docs/superpowers/plans`: design and plan
