# Creature Lab

On Windows, double-click **Creature Lab.cmd** in a built checkout. To build with Visual Studio 2022 and CMake, run these commands from this repository root.

    cmake -B build
    cmake --build build --config Release -j4
    build\tests\Release\neo_tests.exe creature
    build\src\app\Release\neohumans.exe --creatures

On single-configuration builds use build/src/app/neohumans --creatures. Add --species 1 through 9 to open a specific template. Without --creatures, --species starts a battle with the selected template as Skylance. Launching without either option keeps the normal lineup.

## Make a creature

Try Glass mantis, keep its four arms, switch Skull to three heads and change Hide to wings. Use R on Hide to explore different tails, backs and colors while keeping the same skeleton and heads.

| Action | Controls |
| --- | --- |
| Previous or next template | [ or ], or click either end of the name |
| Change panel | Tab or click Frame, Skull or Hide |
| Select and change a trait | Up/down then left/right, or click the left/right half of its row |
| Randomize just this panel | R, using the session seed |
| Undo up to 64 changes | Z |
| Orbit, zoom, toggle walk | Hold A/D, mouse wheel, Space |
| Choose a save slot | 1 through 9, or click Slot |
| Save or load | S overwrites the selected slot, L restores it |
| Play this design | Enter starts the mission. Save first if you want to edit it again later. |

Files named creature-1.txt through creature-9.txt live in the working directory, which is the checkout root when using the launcher. The lab stores every choice in plain text. Starting a mission replaces Skylance's appearance in memory for this session. Powers, hit detection, team and movement rules still use the original hero.

## Add a template

Edit assets/data/creatures.txt. The first choice of each trait is its default. Sizes use percentage steps. Hock controls the bend between the knee and foot. A head count of zero puts facial features on the chest. Set jaw to blank, eyes to zero and crown to none for a featureless torso.

    [creature Lantern drake]
    hunch = 75
    arms = 0
    jaw = beak
    gaze = luminous
    crown = horns
    back = wings
    tails = 2
    tip = barb

Copy the updated file into the executable's assets/data folder for an existing build. A unit in assets/data/units.txt can select a template with creature = Lantern drake and override individual traits on subsequent lines. Use the choices listed on the three pages. The preset validator rejects unknown options. New mesh features need implementation in src/client/creature.cpp.

## Scope

The generator uses the shared 16-bone animation hierarchy. It changes joint positions and builds faceted geometry directly from the settings. Primary limbs use battle actions. Extra arm pairs attach at the ribs and sway, multiple heads share the head rotation, and tails pivot at the pelvis. Combinations can intersect or reach through the floor. There is no free placement, independent attack control for extra limbs, or quadruped locomotion yet.

The lab reuses one preview rig. Battle looks cache lower-detail geometry by design. The renderer transforms these triangles on the CPU and submits them through the solid pass. Profile larger crowds before assigning detailed monsters to many units.

## Quick Battle

Launch **Quick Battle.cmd** or run the game with `--debug`. Press **F2** during a battle or in Creature Lab to open setup. The first time you open setup from the lab, the current design fills the first player slot. Subsequent visits keep your squad. The Saved tab also lists the latest lab design and valid local saves. Save in the lab before leaving if you want to keep editing later.

- Click a roster tab and a unit to preview it. Tab and the arrow keys also work. Use **K** on a beast or saved design to choose a hero kit before adding it. The kit supplies movement, height, health, basic attack and powers. Changes to the preview leave existing slots alone.
- **A** adds to your squad (four slots), **E** adds to opposition (eight slots). Both sides accept heroes, bosses and creatures. Click **x** on a row to remove it. **C** clears your squad and **X** clears opponents.
- Set **Height** before adding a unit, or adjust any squad or enemy slot independently. Click **– / +** or scroll over the height control for 0.1 m steps. Hold **Shift** for 1 m steps. Click the number to reset to the original height. Keyboard **- / =** and **0** adjust and reset the preview.
- Heights range from 0.5 to 24 m. The preview fits tall units to the window and shows a 1.8 m reference. Height changes take effect at the next battle start. They affect radius, mass, stride, reach and trampling through the existing simulation rules. Health and power definitions stay with the kit. These overrides belong to the Quick Battle lineup and do not modify saved creatures.
- **R** previews a new hero with randomized colors and powers. **S** replaces the whole squad with four rolls. **F** replaces opponents with four random foes. Pass `--seed N` to repeat the same rolls and city.
- **Enter** starts a fresh skirmish. Leave enemies empty for free practice. No civilians or mission waves spawn. **Esc** or **F2** backs out of setup without restarting a live battle.
- Use **1–4** to select a player slot, right-click to move or attack and use **Q/W/E** for powers at the cursor. **Space** pauses the action. Press **F2** to change the lineup.
