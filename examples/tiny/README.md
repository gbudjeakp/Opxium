# tiny

A whole game in one C file: two platformer levels, animated pixel art, a water shader, a glow when
you pick up a coin, and a score. There are no picture files; levels and art are text in `main.c`.

```bash
make run        # from this folder
make live       # the same, and start again every time you save main.c
```

From the Opxium engine folder, `make tiny` does the same, and `make project my-game FROM=tiny`
makes your own copy.

Move with A and D or the arrow keys, jump with Space. Collect every coin, then touch the door.

## Things to try

1. Put another `o` in `MEADOW`. Save. There is another coin.
2. Give the hero a hat: change a few characters in `HERO`.
3. Make the water faster: change `1.6` in `assets/shaders/water.frag` while the game runs.
4. Add a third level: copy `CAVE`, register it in `start`, and go to it from the door.
5. Use your own art: save a drawing as `assets/sprites/hero.aseprite` (or `.gif`, `.png`) with the
   clips `idle`, `run` and `air`, and load it with
   `opx_assets_art(engine, "sprites/hero.aseprite")` instead of `opx_assets_pixels`.
