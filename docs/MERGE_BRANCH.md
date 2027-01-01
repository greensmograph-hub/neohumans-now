# The merge branch

`claude/project-thread-81s6oi` combines the work of three agents. Work lands on their own branches; this one only
collects it. The source branches are never changed from here.

An agent may also merge its own work straight into this branch. Then:

- Pull first, merge rather than rebase, and never force-push: others push here too.
- Follow [CLAUDE.md](../CLAUDE.md), above all no outside libraries, and operating-system calls only in `src/platform`.
- Run the tests, and update your row in the table below.

| Branch | Taken up to | What came in | What was left out |
|---|---|---|---|
| `claude/project-thread-68oy9e` | 82c07af | Everything | Nothing |
| `codex/work` | bd13cd5 | The body shader text split in two, for Visual Studio versions that refuse very long strings | The Creature Lab program, `creatures.txt` and launcher: a second creature system beside `src/beast` and `src/lair` |
| `antigravity/work` | 4536a65 | Procedural SFX engine (`src/audio`), cross-platform OS audio backends (`src/platform`), 3D spatial acoustics (zoom-altitude listener, ITD/head-shadow, propagation delay, thickness-aware voxel occlusion, city reverb bus), 4-layer dynamic ambient soundscape, `assets/data/sounds.txt`, audio tests, and `CHANGELOG.md` | Nothing |

The Creature Lab's nine monsters, step-through choices and one-page randomize are being rebuilt in our own creature
creator and arrive here from there.

`codex/work` is recorded in git as merged although the Lab was left out. Later merges of it therefore bring only its
newer commits, and changes to Lab files show up as "deleted by us" conflicts. To see the Lab itself, use `codex/work`.
