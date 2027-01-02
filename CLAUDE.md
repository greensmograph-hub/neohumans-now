Read docs/ARCHITECTURE.md before changing code, and docs/CAMPAIGN_OVERHAUL.md before working on the campaign, factions,
armies or city: it says what is decided and who is building which part. In short:

- No libraries. Operating-system APIs only, and only inside `src/platform`.
- A module may include only the modules in its `DEPS` (tests/layering_test.cpp checks).
- `src/game` is a fixed 30 Hz simulation and must stay repeatable: use `Game::rng`, never the clock, `rand()` or unordered iteration.
- Size rules live in `src/game/scale.h`. Never write "if kaiju".
- Content goes in `assets/data/*.txt`, not in C++.
- It has to run well on weak integrated graphics. Check the numbers printed by `--frames` before and after.

Build and test: `cmake -B build && cmake --build build -j4 && ./build/tests/neo_tests` (an argument runs only matching tests).
See it without a screen: `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1280x720x24" build/src/app/neohumans --demo --skip 20 --shot 30:out/a.png`
