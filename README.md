# Quantum Wing

A space shooter you play with your body, in front of a phone or PC camera. Lean to fly, punch to fire,
swipe for the ion sweep, push both fists for missiles, cross your arms for the shield. One player or two
players side by side on the same camera, each flying their own ship. English and Arabic.

Built on the Quantum Slice engine (Quantum-Billing-Company/ninja).

![Two players](docs/screenshots/play-two-players.jpg)

| | |
|---|---|
| ![Title](docs/screenshots/title.jpg) | ![Choose your ship](docs/screenshots/choose-ship.jpg) |
| ![How to play](docs/screenshots/how-to-play.jpg) | ![Results](docs/screenshots/results.jpg) |

## Moves

| Move | Do this |
|---|---|
| Fly | Lean or step left and right, crouch to dive, stand tall to climb |
| Bank | Arms out like wings, tilt them |
| Boost | Run in place |
| Barrel roll | Hop quickly to one side |
| Lasers | Punch forward, keep a fist forward to keep firing |
| Ion sweep | Swipe one arm across your body |
| Missiles | Push both fists forward together |
| Shield | Cross your forearms in front of your chest |
| Nova | Both hands up high, then pull them down hard |
| Pause | Hold both hands up for a moment |

Ships: **Saqr** (interceptor), **Noor** (fast scout), **Raad** (gunship). Every fifth wave brings a carrier.

On PC you can also play with the keyboard: arrows or WASD to fly, Space lasers, X missiles, Z ion sweep,
C shield, V nova, B boost, Q and E barrel roll.

## Builds

Every push to `main` builds these in GitHub Actions (download them from the run's artifacts):

- **Android**: `quantum-wing.apk` and `quantum-wing.aab` (MediaPipe pose tracking on the phone)
- **Windows**: `QuantumWing-windows-x64.zip`
- **Ubuntu**: `QuantumWing-linux-x64.tar.gz` and `QuantumWing-ubuntu-amd64.deb`
  (Windows and Ubuntu track the body with MediaPipe pose models through ONNX Runtime)

## Build it yourself

```
# tests and the SDL2 desktop test build
cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build

# screenshots without a camera
./build/wing_desktop --shot out.png --scene versus --advance 14

# PC game (needs SDL3 and ONNX Runtime)
cmake -S . -B build-pc -DNS_PC=ON -DCMAKE_PREFIX_PATH=<sdl3> -DONNXRUNTIME_DIR=<onnxruntime>
cmake --build build-pc --target quantum-wing
```

Android: open `android/` in Android Studio, or `cd android && ./gradlew assembleRelease`.

Design notes and the first concept pictures are in [docs/DESIGN.md](docs/DESIGN.md).
The launcher icon is drawn by `tools/icon/make_icon.py`.
