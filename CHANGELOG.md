# Neohumans Now changelog

This log covers work on `codex/work` from its creation. Dates follow Git commit dates. Entries are newest first.

## 2027-01-01

### City props and environmental reference review

- Added 16 original voxel props across the warehouse loading yard, utility site and bank plaza. Added material-specific debris, three explosive objects and movement obstacles that clear on destruction. Existing yard clutter gives way to the stations.
- Added [City Props.cmd](City%20Props.cmd) with four starting camera views of the regular mission. No changes to saved data or battle controls. The forklift and fountain are static scenery. See the [catalog and reference review](docs/CITY_PROPS.md).
- Reviewed 85 map thumbnails. Built Release, inspected four in-game views and passed 39 tests including prop spacing, navigation after removal and the flux cell chain reaction.

### Civilization and faction design

- Added the [faction generator proposal](docs/FACTIONS.md) with ten faction concepts, three eras of Tidekeeper history, a playable roster recipe and a staged test plan. Checked local references and kit IDs against the current data. No runtime, control or save changes.

### Mantles and the archive inventory

- Added ten original Mantles outfits, ten animated cape cuts, ten procedural weaves, ten weapons, ten offhand props and ten armor pieces. Random hero rolls can draw from the collection. Existing numeric cape indices remain valid. The optional `cape_weave` look field defaults to plain.
- In Quick Battle, M cycles Mantles, T shows gear controls, L cycles cuts and P cycles weaves. Shift reverses. B turns the preview around. The preview now draws animated cloth using the battle renderer. Back attachments can intersect fabric, so the outfits leave that slot clear.
- Extended the reference inventory to nested ZIP directories and inspected 233 Meshworks previews. See [coverage and exceptions](docs/ARCHIVE_REVIEW.md) and the [equipment guide](docs/MANTLES.md). No source assets imported.
- Verified the Release build, 37 tests, front and rear previews for all ten outfits and a four-hero battle launch. Updated the waist cycling test to follow the catalog length. Adjusted grip lengths and prop clearance after reviewing the render.

### Crossroads gear and fabric collection

- Added ten original outfits, 30 wearable pieces, 20 hand and offhand props, ten procedural fabrics and ten pixel badges. Random hero generation can select these pieces or a complete outfit. All equipment is cosmetic.
- Quick Battle now offers **J** for Crossroads, **T** for the gear page, **7/8** for hands, **9** for fabric and **G** for badges. Adjusted shoulder fit for large heroes.
- Recorded the [archive inventory, scope and equipment list](docs/CROSSROADS.md). Reviewed all 60 outer ZIP listings and a sample of nested contents. No archived assets shipped.
- Passed all 35 tests on Windows Release, reviewed ten outfit previews and launched a four-hero battle.

### Skyline costume collection

- Added 24 original interchangeable parts across four coordinated outfits in the creator catalog. Daybreak uses solar motifs, Deep Orbit uses pressure gear, Switchyard uses cable equipment and Night Garden uses thorn and petal shapes.
- In Quick Battle's Heroes tab, **O** cycles outfits and restores the original suit after the fourth. **1–6** cycle head, shoulders, wrists, waist, shins and back. Hold Shift to reverse. **B** toggles the rear view. Add the preview to either side after editing.
- Random heroes can roll the new parts. Equipment is cosmetic, stays in the session and does not change powers or stats. Switching outfits replaces individual edits in the preview.
- Built Windows Release, passed all six Quick Battle tests, checked front and rear previews and launched a four-hero squad wearing the collection.

### Hero costume starter pack

- Added nine cosmetic parts for human heroes. The pack includes sport goggles, a half helm, shoulder caps, cuffs, bracers, clasp and utility belts, knee pads and greaves.
- In Quick Battle, click a costume row or press **1–5** on the Heroes tab before adding the preview to a team. Hold Shift to cycle backward. Random hero and squad rolls can equip the new parts. Existing picks keep their outfits.
- Added mirrored wrist and shin attachments and a fitted belt slot for preview and battle. Colors follow the hero's costume. These parts do not change stats or powers. Choices stay in the session without a separate costume save.
- Verified the Windows Release build and all five Quick Battle tests. Previewed two different builds, adjusted belt fit and shoulder sizing, and launched equipped heroes in combat.

### Project history

- Added this changelog and a branch-specific maintenance instruction in [AGENTS.md](AGENTS.md). Backfilled the branch history through `9676266`.

### Individual heights in Quick Battle · `9676266`

- Added independent height controls for the preview and every player and enemy slot. Heroes, creatures, bosses and duplicate picks can each be 0.5–24 m tall.
- Click **− / +** or scroll for 0.1 m steps. Hold **Shift** for 1 m steps. Click a height to restore its default. The preview also accepts **−**, **=** and **0** and shows a 1.8 m reference.
- Heights apply when starting a battle. The existing scale rules adjust mass, collision radius, stride, reach and trampling. Health, powers and saved creature designs stay unchanged.
- Verified all 32 tests passed. Tested the same Glass Mantis at 2.25 m and 7.55 m in one battle, plus automated checks at both height limits.

### Quick Battle and playable creatures · `c7997ed`

- Added [Quick Battle.cmd](Quick%20Battle.cmd), `--debug` and **F2** from battle or Creature Lab. Preview a roster entry, add it to either side and assemble up to four player units and eight opponents.
- Added individual hero rolls, random squads and opposition, removable slots and repeatable rolls with `--seed`. Generated heroes remix existing abilities and costume colors.
- Made creature presets, local saves and the active lab design playable with a selectable hero kit. Use **1–4** to select a unit, right-click to move or attack and **Q/W/E** for powers.
- Added skirmishes with only the selected teams, free practice with no enemies, spacing for large units and creature portraits. **Esc** returns to the previous session without starting a new battle.
- Verified all 31 tests passed. Tested a mixed creature and hero battle, movement orders, practice, reopening setup and resuming play.

### Creature Lab · `bd13cd5`

- Added [Creature Lab.cmd](Creature%20Lab.cmd), `--creatures`, `--species` and a [creator and battle guide](docs/CREATURES.md).
- Added nine [data-driven presets](assets/data/creatures.txt) covering mammal, bird, insect, reptile, armored, multi-headed and headless forms. Added adjustable proportions, bent legs, jaws, eyes, crowns, hands, feet, back features, tails and colors.
- Built procedural geometry on the shared 16-bone animation hierarchy, with separate preview and battle detail, cached designs and secondary motion for appendages.
- Added live orbit, zoom, walk preview, page-specific mutation, 64-step undo and nine local text save slots. Entering the standard mission from the lab temporarily gives Skylance the design.
- Fixed the Windows compiler's string-length error by splitting the costume shader literal without changing its contents.
- Verified all 28 tests passed. Rendered all nine presets, checked 160 designs at both detail levels and compared a 30-frame battle checksum with the baseline.
- Known limits include possible intersections at extreme proportions, shared head rotation and no independent attacks for extra arms. The generator currently supports bipeds.

### Branch setup and creator integration · `35d68bf`

- Created an isolated `codex/work` worktree from `origin/main` at `b8ae132`. Kept the existing Antigravity checkout and its edits intact.
- Merged Claude's creator foundation at `d18c283`, including adjustable MakeHuman bodies, costume painting and modular parts. The snapshot exposed preview and rendering code without a connected editor screen.

### First branch publication

- Published `codex/work` to `origin` at `bd13cd5` after the Creature Lab work and verified the remote commit. No merge into main.
