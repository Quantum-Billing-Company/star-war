# Concept renders

Makes the screenshots in `docs/concepts/`. Needs `pip install bpy pillow numpy`.

    for s in battle missiles nova hangar; do
      python3 scene.py $s raw/$s.png 48 1600   # Blender Cycles render
      python3 post.py raw/$s.png final/$s.png  # bloom and vignette
    done
    python3 overlay.py final/battle.png 1-gameplay-lasers.png
    python3 overlay.py final/missiles.png 2-missiles-and-shield.png
    python3 overlay.py final/nova.png 3-nova-special.png
    python3 overlay.py final/hangar.png 4-ship-select.png
    python3 overlay.py final/battle.png 5-gestures.png
