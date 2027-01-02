# Technical changelog

What changed in the code, by branch. The plain-language list with version numbers is [CHANGELOG.md](../CHANGELOG.md).

## [Unreleased] — `merge/integration`

### Added
- **Drawn menu pages (`src/warmap/tree.cpp`, `src/warmap/lab.cpp`, `src/creator/icons.cpp`)**: `Ui` has `icon()`, `disc()`, `ring()` and `line()`. The pictures are 9 by 9 pixels written out in `icons.cpp`. Research and the lab fill the screen through `WarMap::board()`; `detail()` and `nextStep()` fill their box.
- **Menu tidy-up (`src/warmap/*`, `src/creator/home.cpp`, `src/creator/creator.cpp`)**: new shared pieces in `WarMap` for list pages: `item()` is one line (name, price or state) and `about(rect, title, text)` fills the box under a sheet's list, or becomes a tip outside a sheet. New campaign pages should use these and not wrap paragraphs into rows.
- **GUI Reorganization — Phase 2 (`src/creator/home.h`, `src/creator/home.cpp`, `src/creator/creator.*`, `src/creator/pages.cpp`, `src/lair/lair.*`, `src/warmap/warmap.cpp`, `src/app/main.cpp`)**:
  - Added `Home` (`Screen::Home`) as the default startup Main Menu with a live 3D rotatable V-formation showcase of the active squad (with capes & elemental auras), left-column Campaign / Comic Story / Learn to Play / Studios / Quit, right-column Quick Battle & inline Custom Sandbox spawn picker, and a unified top nav bar (`Play`, `Hero Studio`, `Team`, `Creatures`, `Saves`, `Options`).
  - Cleaned `Creator::heroesPage()` into a focused Hero Roster + active squad picker with a `Play` return button, unified `Lair`'s top bar (`Play`, `Heroes`, `Saves`, `Options`, `F10`), and added an `Opts` button on `WarMap::topBar()`.
- **GUI Reorganization — Phase 1 (`src/client/client.*`, `src/client/controls.cpp`, `src/client/hud.cpp`, `src/creator/creator.cpp`, `src/creator/options.*`, `src/app/main.cpp`)**:
  - Fixed vertical HUD collision between `drawSquads()` and the Formation & Rescue bar in `Client::drawHud()` and enabled the Formation bar in army-only battles (`!team.empty() || hasSquads`).
  - Replaced the non-clickable minimap text hint with clickable **`Menu`**, **`Options`**, and **`Help`** buttons, and added an **`Esc`** in-battle Pause Menu overlay (`openPauseMenu()` / `closePauseMenu()` / `drawPauseMenu()`) that pauses gameplay and offers Resume, Save/Load, Options, Controls & Help, and Return to Map / Main Menu.
  - Renamed Creator bottom-bar `Save` to **`Save Hero`** and moved the **Speed Test** launcher out of the Creator top bar into `Options → General → Diagnostics` (`options.wantSpeedTest`).
- **Multi-Slot Save Game Manager (`src/creator/saves.h`, `src/creator/saves.cpp`, `src/creator/options.*`, `src/creator/creator.*`, `src/creator/pages.cpp`, `src/app/main.cpp`)**:
  - Built `SaveManager` storing self-contained `.sav` files in `userDataDir()/saves/` using the engine's `DataBlock` format (`[save meta]` + `saveTeam()`), capturing story chapter/time/seed, full `TeamRecord` (careers, XP, levels, perks, injuries, bonds, reputation, rescues, crew), active squad roster, and formation/rescue toggles.
  - Added a 5th **`Saves`** tab in `Options` (`Save New`, `Load`, `Play`, `Overwrite` with confirmation, inline `Rename`, `Copy`, `Delete` with confirmation) plus **`Saves`** / **`Manage saves`** shortcuts in the Hero Creator and automatic `autosave.sav` updates on story checkpoints.
- **Global Team Formation Presets, Radius Sliders & Auto-Rescue Toggle (`src/game/game.h`, `src/game/game.cpp`, `src/game/movement.cpp`, `src/game/travel.cpp`, `src/game/orders.cpp`, `src/client/client.*`, `src/client/hud.cpp`, `src/creator/options.cpp`, `src/app/main.cpp`)**:
  - Added `Formation` (`Free`, `StayClose`, `SpreadOut`, `Grounded`), `FormationConfig` (`stayCloseMax` 3–20 m, `spreadOutMin` 3–24 m, persisted in `[settings formation]` and editable live in `Options → General`), and `bool autoRescue` on `Game`, exposed as a compact toggle bar (`Free`, `Stay Close`, `Spread Out`, `Grounded`, `+ Rescue`) with hover tooltips centered above the battle hero cards in `Client::drawHud()`.
  - `StayClose`: idle heroes farther than `7.5 m` from the active combat/team centroid automatically regroup into a tight formation (and group move orders tighten spacing).
  - `SpreadOut`: enforces `8.5 m` minimum separation between living allies (including mid-fight spacing for ranged units while firing on the move) and widens group move order spread to `8.5 m`.
  - `Grounded`: prevents flying heroes from taking off in `steerTo()` / `startTrip()` / `endTrip()` and smoothly lands airborne heroes in `moveAir()`.
  - `autoRescue`: idle heroes and minions automatically seek downed bleeding allies (priority 1, using ready heal/revive powers or standing beside them) and fallen civilians/officers (priority 2) within `36 m` with ally de-duplication.
- **Power Element Themes, Costume Elemental Auras & New Traversal Styles (`assets/data/creator.txt`, `assets/data/travel.txt`, `combat/data/travel.def`, `src/creator/*`, `src/client/*`, `src/game/*`)**:
  - Added `[style power_fx]` (`as_power`, `fire`, `ice`, `lightning`, `toxic`, `void`, `ki`, `psychic`, `cosmic`, `sonic`, `tech`) on the Powers page (`src/creator/pages.cpp`), persisted via `lookKey()`/`wearOutfit()` (`src/creator/hero.cpp`), and applied via `applyPowerTheme()`/`themeTag()` across explosions, impacts, muzzles, beams, slashes, waves, projectiles, and element-matched SFX in `src/client/client.cpp`.
  - Added `[style aura]` (`none`, `flames`, `frost`, `toxic`, `void`, `ki`, `lightning`, `cosmic`, `radiant`) on the Costume page, rendered via `drawAura()`/`auraTint()` (`src/client/figure.h`, `src/client/figure.cpp`) in both `Creator::drawStage()` and `Client::drawUnit()`.
  - Added `Motion::Hover`, `Motion::Burrow`, and `Motion::Roll` in `src/game/travel.h`, `src/game/defs.cpp`, `src/game/game.cpp`, `src/game/travel.cpp`, `src/client/travel_look.cpp`, `assets/data/travel.txt`, `assets/data/creator.txt`, and `combat/data/travel.def` (with upright levitation rings, subterranean mound + eruption knockback, and high-speed spin-dash energy shell + knockback).
- **Global Live Difficulty Tuners (`src/game/game.h`, `src/game/powers.cpp`, `src/game/physics.cpp`, `src/game/team.cpp`, `combat/*`, `src/creator/options.*`, `src/app/main.cpp`)**:
  - Added `DifficultyConfig` (hero damage, hero toughness, enemy damage, enemy toughness, knockback force, destruction force, bleed-out timer scale, XP gain scale) synced live to `Game` and `CombatRules::setBleedOutScale()`.
  - Added a 4th **Difficulty** tab in `Options` with `Easy` / `Standard` / `Heroic` / `Brutal` presets, 8 sliders, `Reset defaults`, and `[settings difficulty]` persistence in `settings.txt`.
- **Downed Bleed-Out Countdown & Ally Revive (`combat/include/combat/world.h`, `combat/src/resolve.cpp`, `src/combat/*`, `src/game/*`, `src/client/hud.cpp`, `src/client/controls.cpp`)**:
  - Exposed `World::bleedOutLeft()` and `World::revive()` through `Vitals::bleedOut`/`bleedOutMax` and `CombatRules::revive()`.
  - Enabled `Op::Heal`/`Op::Repair` and `PowerShape::Ward` powers to revive `Life::Downed` allies before bleed-out expires, and added proximity field rescue (`2.5 s` standing within `2.8 m`, `2×` faster for `field_medic`) with right-click snap-to-downed-ally support.
  - Added pulsing overhead `DOWN <N>s` / `REVIVING <N>s` countdown bars with a red-and-gold heroic medkit badge, pulsing red body glow/silhouette/outline filter, expanding ground beacon ring, blinking red minimap cross, and hero-card portrait/bar timers (`<N>s` → `OUT`, plus click-to-focus on downed cards); also enlarged downed civilian medkit icons (`9u` → `14u`) and minimap crosses in `src/client/city_hud.cpp`.
- **Held Weapon Hand Grip Hotfix (`src/client/parts.h`, `src/client/parts.cpp`)**:
  - Added `Fit::handAt` computed in `Parts::fit()` as the neutral-space centroid of `HandR` vertices (`v.bone0 == HandR && v.weight0 >= 128`) so `InHand` weapons sit centered inside the palm/fingers across all body shapes instead of floating beside the wrist at `{0, -0.06 * f.hand, 0}`.
- **Mid-Air Ragdoll Juggling & Hero Card Jump (`src/game/powers.cpp`, `src/game/orders.cpp`, `src/game/physics.cpp`, `src/client/hud.cpp`)**:
  - Hitting an airborne `Move::Thrown` enemy in `Game::hitUnit()` now applies an upward juggle impulse (`3–9.5 m/s` scaled by `knockScale` and force), with expanded melee vertical reach (`1.6x` hero height in `Game::engage()`) and projectile hit radius (`1.35x` in `Game::tickProjectiles()`) against mid-air targets.
  - Double-clicking a HUD hero card now immediately solos that hero (`selected_ = {id}`) and jumps `wantFocus_` to their position on the map.
- **Ranged Fire-on-the-Move, Queued Attack Chaining & Select-All Hotkey (`src/game/orders.cpp`, `src/game/game.cpp`, `src/client/client.*`, `src/client/controls.cpp`, `src/creator/options.cpp`)**:
  - Added `Game::fireOnTheMove()` so non-crouched ranged units (`range >= 6 m`) shoot valid targets in range/LOS while executing `Move`, `Patrol`, and `TravelTo` orders without stopping.
  - Upgraded Shift-queued `Order::Attack` in `Game::command()` and `Game::runOrders()` to preserve the currently engaged target when queueing a second target, skip duplicate back-to-back targets, immediately advance past downed targets on the same tick, and draw red target rings on queued enemies in `Client::drawGroundMarks()`.
  - Added rebindable `Action::SelectAll` (default `Key::Equals`, `=`) in `ControlConfig`, `Options → Controls`, and the HUD Help panel.
- **Hero Card Squad Selection (`src/client/hud.cpp`, `src/client/client.h`)**:
  - Single-clicking a HUD hero card adds that hero to `selected_` (if not already present) and makes it the active hero (`active_`); double-clicking a hero card deselects all other units so only that hero is selected (double-clicking when already solo focuses the camera on them).
- **Options Menu, Mouse Config & Rebindable Controls (`src/creator/options.*`, `src/client/client.h`, `src/client/controls.cpp`, `src/platform/*`, `src/app/main.cpp`)**:
  - Added `Key::CapsLock` across Win32 (`VK_CAPITAL`), Linux (`XK_Caps_Lock`), and macOS (`NSEventModifierFlagCapsLock`), and enabled `Enter`, `Shift`, `CapsLock`, `Ctrl`, `Alt`, and `Cmd` in `Options` keybinding (while keeping `Enter` for post-battle retry/continue).
  - Added `ControlConfig` and 29 rebindable `Action` slots with `keyName()` / `keyFromName()`, mouse button swap, screen-edge scroll toggle, scroll/pan/zoom speed multipliers, and pan/zoom invert toggles.
  - Built 3-tab `Options` screen (`General`, `Mouse & Camera`, `Controls`) accessible via the `Options` button in the Hero Creator or `F10` in battle/menu, with conflict-swapping key rebinding and per-tab `Reset defaults`.
  - Extended `settings.txt` persistence to save/load `[settings picture]` (volume, muted, perf, quality, speed), `[settings mouse]`, and `[settings keys]`.
- **Footstep SFX Routing & New Mecha Step Bank (`src/client/client.cpp`, `assets/data/sounds.txt`, `assets/sounds/`)**:
  - Restricted mecha footsteps on `Fx::Footfall` to units whose `def->body == "mecha"` (Scrapjack and Robot-form heroes) so organic/flesh giants and kaiju use the non-metallic `footfall` sound.
  - Replaced the old `Mecha Sounds` footsteps with the new normalized mono 16-bit 44.1 kHz sets: 3-way round-robin `mech_step` (`mech_step_1..3.wav`) for standard mechs (`f.size <= 3.5`) and 2-way round-robin `heavy_mech_step` (`heavy_mech_step_1..2.wav`) for massive mechs (`f.size > 3.5`, e.g., Scrapjack and giant robots).
- **Custom Test Map Generator & Enemy Spawn Picker (`src/game/mission.cpp`, `src/client/client.*`, `src/creator/pages.cpp`, `src/app/main.cpp`)**:
  - Added `Game::startCustom()` and `Game::tickCustom()` with `SpawnEntry` so test battles generate any biome (`City`, `Bay`, `Forest`, `Desert`, `Mountains`, `Coast`, with optional `cityEdge`) and spawn only the chosen enemies (or an empty free-roam sandbox when 0 enemies are picked), bypassing the default Bank Job / Scrapjack / Old Brine / Bay / Wilds waves.
  - Added `Story` / `Custom test` toggle, `Map seed` stepper + `New` random seed button on the `Heroes` page, and a `Test enemies` side panel (`Creator::customDetail`) with `Clear`, `Quick squad`, and per-unit count steppers across Syndicate, Bosses, Water, and Creatures.
  - Added `--custom` and `--spawn ID[:N],...` CLI flags in `src/app/main.cpp`.
- **Procedural Humanoid Animation Upgrades (`src/client/animation.cpp`)**:
  - Extracted 3D bone rotation curves from `UAL1_Standard.glb` and `UAL2_Standard.glb` and modeled them directly into the 16-bone procedural posing system: staggered athletic idle (`Idle_Loop`), deep stealth crouch (`Crouch_Idle_Loop`), boxer combat guard (`Punch_Jab`/`Cross`), pelvis lateral roll + chest counter-twist + head stabilization + ankle push-off/heel-strike + dynamic elbow pump in `run()`, full hip-to-chest whip in 3-hit `Strike`/`Hurl`/`Swing`, muzzle recoil in `Shoot`, angled caster stance in `Cast`, two-stage `LayToIdle` `GetUp`, and reactive `Hit_Chest` flinch overlay on `Unit::hitFlash`.
  - Connected weapon-aware combat stances and 3-hit melee combos directly to `UnitDef::look`'s `weapon` and `offhand` parts: 1H blades (`Sword_Regular_A/B/C` forehand/backhand/cleave), 2H heavy hammers/axes/mauls (`Sword_Heavy_Combo` sweep/crush/rising cleave), polearms/spears/staffs (thrust/sweep/smash), claws (alternating rakes + X-rend), and offhand shields (`Idle_Shield_Loop` guard + `Shield_OneShot` shield bash finisher).
  - Added `/assets/*.zip` to `.gitignore` so raw external animation zip packs stay out of git.
- **Hybrid WAV + Procedural SFX Bank (`assets/sounds/`, `src/audio`)**:
  - Added multi-sample round-robin (`samples = ...`) and automatic full-length WAV playback (`autoLength`) to `src/audio/synth.*` and `src/audio/audio.cpp`.
  - Curated, trimmed, normalized, and converted 84 mono 16-bit 44.1 kHz `.wav` foley/impact clips (~6.67 MB total) into `assets/sounds/` covering 56 named sound events in `assets/data/sounds.txt`: 4-way round-robin core combat/blasts/lightning/energy/roars, live-wired `ice`, `fire_hit`, `malfunction`, `mech_step`, `teleport`, `beast_down`, auto-playing `Fx::Cue` sounds, plus ready-to-use weapons, tech, mystic, and creature vocal banks (`shotgun`, `heavy_gun`, `reload`, `beam_charge`, `tech_on`, `crit_hit`, `leap`, `fire_whoosh`, `mystic_cast`, `circuit_zap`, `beast_growl`, `beast_grunt`, `beast_hiss`, `beast_snarl`, `beast_croak`).
  - Added raw external pack directories to `.gitignore` so only curated `assets/sounds/*.wav` files are tracked in git.
- **3D City Props, Utility Hazards & Costume Assets (merged from `codex/work` up to `33b8740`)**:
  - Added 16 destructible city props & utility hazards (`src/client/street_props.*`, `src/world/world.*`, `src/world/city.cpp`, `docs/CITY_PROPS.md`): freight crate, pallet stack, cable reel, forklift, gas rack (4 m blast), site generator (3 m blast), work barrier, work light, flux cell (5 m chain-reaction blast), control desk, relay mast, call box, lunch cart, flower tub, plaza fountain, and news box—with full carrying/throwing metadata and tailored destruction debris & spatial SFX (energy/spark blasts for flux cells & generators, fire blasts for gas racks, stone + water splash for fountains, wood/metal/stone debris).
  - Added expanded hero costume parts, back slot, animated cape customization, procedural fabric patterns & badges (`src/client/parts.*`, `src/client/figure.cpp`, `src/gfx/shaders.h`, `assets/data/creator.txt`), Skyline, Crossroads, and Mantles outfit collections, and design documentation (`docs/CROSSROADS.md`, `docs/MANTLES.md`, `docs/FACTIONS.md`, `docs/ARCHIVE_REVIEW.md`).
- **Cross-platform OS audio stream (`src/platform`)**:
  - Added pull-based stereo float32 `AudioStream` interface in `src/platform/platform.h`.
  - Implemented zero-dependency OS audio backends: Windows `winmm` (`src/platform/audio_win32.cpp`), macOS `AudioToolbox` (`src/platform/audio_mac.cpp`), and Linux dynamic ALSA via `dlopen` (`src/platform/audio_linux.cpp`, with silent fallback on headless systems).
- **Procedural SFX engine & WAV I/O (`src/audio`)**:
  - Added new layered `audio` module (`DEPS core platform`) registered in `CMakeLists.txt` and documented in `docs/ARCHITECTURE.md`.
  - Built zero-allocation real-time synthesizer (`src/audio/synth.*`) supporting `sine`, `triangle`, `saw`, `square`, `noise`, `pink`, `brown`, `crackle`, `metal` (inharmonic FM), and `sample` (WAV) waveforms, pitch sweeps, FM modulation, delayed AHD envelopes, swept 2-pole SVF filters, and soft-clip saturation.
  - Added lock-free SPSC command queue, 64-voice fixed mixer pool with per-sound cooldowns and priority/quietest voice stealing, DC blocker, smooth volume/mute ramping, and master soft limiter (`src/audio/audio.*`).
  - Added PCM WAV reader (8/16/24-bit PCM & 32-bit float) and 16-bit WAV writer (`src/audio/wav.*`).
- **3D spatial acoustics & city reverb**:
  - Added zoom-altitude 3D listener (`AudioEngine::listenerAltitude`) so zooming out physically elevates the ear—making ground combat progressively quieter, more muffled, and more reverberant, while zooming in delivers loud, bright, wide stereo.
  - Added true 3D angular panning, interaural time difference (ITD up to ~0.62 ms), per-ear head-shadowing, speed-of-sound propagation delay (`220 m/s`), and subtle radial Doppler pitch shift.
  - Added zero-allocation 4-comb + 2-allpass stereo city reverb bus (`src/audio/reverb.*`).
  - Added thickness-aware voxel line-of-sight occlusion and 4-ray urban canyon enclosure probing in `Client::spatialFor()`.
- **Dynamic procedural ambient soundscape (`src/audio/ambient.*`)**:
  - Added continuous 4-layer stereo ambient bed responding live to camera zoom/altitude (wind), nearby downtown building density (urban hum), river proximity (water rush), active battle/kaiju/explosion heat (distant rumble, ember crackle, faint far sirens), pause state, screen mode (quiet in Hero Creator / Lair), and automatic ducking under foreground SFX.
- **Data-driven sound library & game integration**:
  - Authored 35 named multi-layer sound recipes and `[ambient default]` / reverb tuning in `assets/data/sounds.txt`.
  - Wired all `Fx` events in `src/client/client.cpp` and UI/order/selection/pause feedback in `src/client/controls.cpp`.
  - Added mute (`U`) and volume (`[` / `]`) hotkeys, help overlay entry, `--perf` active SFX voice readout (`src/client/hud.cpp`), and `--mute` CLI flag (`src/app/main.cpp`).
- **Tests (`tests/audio_test.cpp`, `tests/world_test.cpp`, `tests/game_test.cpp`)**:
  - Added 7 automated audio tests (data loading, spatial panning/attenuation, zoom-out loudness & muffling, propagation delay/occlusion/reverb tails, ambient responsiveness & bounds, 64-voice stress testing, and WAV round-trip I/O), plus city prop geometry/navigation and utility-site chain-reaction tests.

### Fixed
- Split `kBodyFS` raw string literal in `src/gfx/shaders.h` to stay under MSVC's 16 KB string literal limit.

---

## Earlier History

### `edbcb1a` / `6fbcbd8` — 2027-01-01
- Started the multi-agent merge branch (`claude/project-thread-81s6oi`) combining Hero Creator, Creature Lair/Bestiary, wilderness biomes, shallow water simulation, traversal styles, and picking up & throwing.

### `d18c283` — 2027-01-01
- Added the adjustable MakeHuman morphable body mesh (`assets/bodies/human.morph`, `tools/mhbake`), shader-driven costume painter, and voxel add-on parts (`src/client/parts.*`, `src/gfx/body.*`, `src/gfx/morph.*`).

### `b21d76d` — 2027-01-01
- Connected the standalone `combat/` data to the client and made procedural city generation repeatable across compilers (`-ffp-contract=off`).

### `ac41059` — 2027-01-01
- Merged combat rules and engine development branches.

### `d38efae` — 2027-01-01
- Added the Neohumans C++20 custom engine (`core`, `platform`, `voxel`, `nav`, `world`, `gfx`, `combat`, `game`, `client`, `app`), destructible voxel cities, pixel-art OpenGL renderer, unit tests (`neo_tests`), and first playable battle.

### `14a10ef` — 2027-01-01
- Added standalone headless C++17 `combat/` rules library covering powers, harm, nerve, scale, flight, water, vehicles/machines, `.def` data files, `combat_arena` CLI, and character creator.

### `c650173` — 2027-01-01
- Initial repository commit.
