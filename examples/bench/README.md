# Bench

A stress test for the engine: a 1024 x 1024 2.5D map with hills and cliffs, and 100 000 things
moving over it while the camera flies around. It is built optimized, as a shared game is, and prints
where the time of each frame goes (`engine->stats`).

    make bench                                  from the engine folder
    BENCH_SPRITES=200000 make bench             more things
    BENCH_ZOOM=0.25 make bench                  further out: a screen with 100 000 tiles and more
    OPXIUM_BENCH_FRAMES=600 make bench          stop after 600 frames and print the averages

Run it before and after a change to the engine to see what the change did.
