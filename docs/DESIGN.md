# Quantum Wing: design (phase 1)

Working name **Quantum Wing** (كوانتم وينج). A space shooter you play with your body in front of a camera:
you are the pilot, the ship follows your body, and each weapon fires on its own arm move.
The game is original: its own ships, enemies, names and look.

## Built on Quantum Slice (ninja)

Same engine and setup as Quantum-Billing-Company/ninja:

- C++17 game core, OpenGL ES 3 on Android, OpenGL 3.3 on Windows and Linux.
- Body tracking: MediaPipe pose (33 points per body) on Android, the same models as ONNX on PC,
  feeding the shared `VisionFeed`; one-euro smoothing per landmark as in `game.cpp`.
- Menus driven by holding a hand over a button, plus mouse and keyboard.
- CI as in ninja: Android APK, Windows zip, Ubuntu .tar.gz and .deb; a picture-driven start test.
- Low graphics mode when there is no GPU (as in Quantum Dash).

The tracker gives wrists, elbows, shoulders, hips and rough fingertips, but not finger shapes,
so every move below is a whole-arm or whole-body move that it can see reliably.

## Moves

| Move | What you do | How it is read from the 33 points |
|---|---|---|
| Fly | Lean or step left/right; crouch to dive, stand tall to climb | Shoulder-hip centre against the calibrated standing pose |
| Bank | Arms out like wings, tilt them | Angle of the wrist-to-wrist line while both arms are out |
| Boost | Run in place | Knee and foot motion, as in Quantum Dash |
| Barrel roll | Quick hop to one side | Fast sideways hip move with both feet up |
| Lasers | Punch forward, either hand | Elbow straightening while the 2D forearm shortens and wrist depth jumps toward the camera |
| Ion sweep | Swipe one arm across the body | Fast wrist path crossing the body centre line (ninja's blade speed) |
| Missiles | Push both hands forward together | Both arms punching within 0.25 s; locks up to 4 targets near the crosshair |
| Shield | Cross forearms in front of the chest, hold | Wrists past the opposite elbows at chest height; drains energy while held |
| Nova | Both hands high, then pull down hard | Both wrists above the head, then a fast drop; needs a full Nova charge |

Aim: lasers and missiles fire toward the crosshair, which follows the ship and leans toward the punching hand.
A short calibration at the start (stand in a T for 2 seconds) sets the neutral pose for each player.

## Ships (pick in the hangar)

- **Saqr**, interceptor: balanced, forward-swept wings, twin wingtip lasers.
- **Noor**, scout: ring wing, fastest, light shield, longest Nova.
- **Raad**, gunship: slow, heavy shield, 6 missiles per salvo.

## Enemies

The Shard swarm: dark crystal fighters with magenta cores; bigger Shard carriers launch waves and
take missiles to break. Later waves add mines and fast diving Shards.

## Modes

Campaign waves with a carrier at the end of each sector, endless survival, and two players side by
side (two ships) as in Quantum Slice versus.

## Concept screenshots

`docs/concepts/`: gameplay, missiles with shield, Nova, hangar, and the move sheet.
They are Blender renders made by `tools/concepts/` to set the look; the game itself renders in real
time and will aim for this look, not match it pixel for pixel.
