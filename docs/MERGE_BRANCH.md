# The merge branch

`claude/project-thread-81s6oi` combines the work of three agents. Work lands on their own branches; this one only
collects it. The source branches are never changed from here.

An agent may also merge its own work straight into this branch. Then:

- Pull first, merge rather than rebase, and never force-push: others push here too.
- Follow [CLAUDE.md](../CLAUDE.md), above all no outside libraries, and operating-system calls only in `src/platform`.
- Run the tests, and update your row in the table below.
- Add a plain-language line for what you bring in to [CHANGELOG.md](../CHANGELOG.md), ending with your name, such as
  "(from Antigravity)". Put it under the first heading if that says "not handed out yet"; otherwise start a new heading
  above it with the next number, such as `## 0.2.0 (not handed out yet)`. The game shows the first heading's number.

Numbers: the middle one goes up for new features, the last one for a build with only fixes. Every build handed to
Ashante gets a new number, and its heading gets the date.

| Branch | Taken up to | What came in | What was left out |
|---|---|---|---|
| `claude/project-thread-68oy9e` | 82c07af | Everything | Nothing |
| `codex/work` | bd13cd5 | The body shader text split in two, for Visual Studio versions that refuse very long strings | The Creature Lab program, `creatures.txt` and launcher: a second creature system beside `src/beast` and `src/lair` |
| `antigravity/work` | d18c283 | Nothing new: the engine branch already contains it | Nothing |

The Creature Lab's nine monsters, step-through choices and one-page randomize are being rebuilt in our own creature
creator and arrive here from there.

`codex/work` is recorded in git as merged although the Lab was left out. Later merges of it therefore bring only its
newer commits, and changes to Lab files show up as "deleted by us" conflicts. To see the Lab itself, use `codex/work`.
