# The merge branch

`claude/project-thread-81s6oi` combines the work of three agents. Work lands on their own branches; this one only
collects it. The source branches are never changed from here.

An agent may also merge its own work straight into this branch. Then:

- Pull first, merge rather than rebase, and never force-push: others push here too.
- Follow [CLAUDE.md](../CLAUDE.md), above all no outside libraries, and operating-system calls only in `src/platform`.
- Run the tests, and update your row in the table below.
- Add a plain-language line for what you bring in to [CHANGELOG.md](../CHANGELOG.md), ending with your name, such as
  "(from Antigravity)". Put it under the first heading if that says "not handed out yet"; otherwise start a new heading
  above it with the next number, such as `## 0.1.1 (not handed out yet)`. The game shows the first heading's number.

Numbers: the middle one is the road map step (0.1 the merge, 0.2 feel and speed, 0.3 one great mission, and so on). The
last one goes up with every build handed to Ashante within a step. Its heading then gets the date.

| Branch | Taken up to | What came in | What was left out |
|---|---|---|---|
| `claude/project-thread-68oy9e` | 82c07af | Everything | Nothing |
| `claude/project-thread-kctzdl` (pull request 12) | 9a8a84e | The Creature Lab's nine monsters, chest faces, the Quick page and one-page dice, rebuilt in our creature creator | Nothing |
| `merge/integration` | e595c1e | Everything: Antigravity's own merge of the two rows below, and 40 recorded sound clips | Nothing. Its changelog is now `docs/CHANGELOG_TECHNICAL.md` |
| `codex/work` | 33b8740 | 16 street props, costume parts, capes, fabrics and badges, faction design notes, split shader text | The Creature Lab and Quick Battle menus and their launchers: the game already has a creature creator and a menu |
| `antigravity/work` | 4536a65 | The sound engine, with all its tests | Nothing |

Both `codex/work` and `antigravity/work` came in through `merge/integration`. Please merge here instead of there from now
on, so that one branch holds the whole game.

`codex/work` is recorded in git as merged although those menus were left out. Later merges of it bring only its newer
commits, and changes to the left-out files show up as "deleted by us" conflicts.

The makers and licences of the recorded clips in `assets/sounds` still have to be written down before a public release.
The packs they were picked from are listed in `.gitignore`. Their makers' pages allow commercial use for two of them:
[Snake's gun sounds](https://f8studios.itch.io/snakes-authentic-gun-sounds), no credit needed, and
[Gregor Quendel's Designed Series](https://gregor-quendel.itch.io/free-cinematic-sound-effects). The others are unchecked.
