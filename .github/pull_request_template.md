<!--
Thanks for contributing! A few notes before you fill this in:
- One topic per PR: a fix and an unrelated feature are two PRs. Small, focused PRs get merged fastest.
- No untested AI code: if you used AI to help write this, you must still compile it, test it in-game, and understand what every line does.
- Merge conflicts: if `main` updates and causes conflicts on your PR, please rebase and resolve them on your branch.
-->

### What does this PR change?
<!-- What it does and why, in a few sentences. For a bug fix: what was wrong and what caused it. -->


### Related issue
<!-- "Fixes #123" closes the issue when this is merged. Leave empty if there is none. -->
Fixes #

### Type of change
- [ ] Bug fix
- [ ] New feature or menu option
- [ ] Translation
- [ ] Addon API (`include/kerosene_addon.h`)
- [ ] Build, installer or docs

### Tested on
<!-- Fill in what you ran it on. "Builds" alone isn't tested: say what you did in game and what you saw. -->
- Emulator / layer and version: <!-- e.g. Vodka v0.5.5, larp 57b0877, Nerr, darner, VIctory -->
- Game build: <!-- e.g. 1.0.2.1 -->
- Kerosene version or commit:
- What I did in game and what I saw:

<!-- Screenshots or a short clip help a lot for anything visual. If you changed something that is logged, paste the relevant lines of ViceHook.log. -->

### Checklist
- [ ] Builds with `build.bat` (or `make` on Linux) with no new warnings
- [ ] Tested in game without crashes
- [ ] Reviewed every changed line personally (no blind AI copy-paste)
- [ ] Not a lab build: nothing depends on `KEROSENE_LAB` / `src/lab.cpp`
- [ ] Did **not** edit `CHANGELOG.md` or the version in `src/version.h`
- [ ] Did **not** touch unrelated language files (to avoid merge conflicts)
- [ ] New menu text has its English entry in `data/locales/en-US.ini` (translations are welcome but optional)
- [ ] If it changes the addon API: `docs/ADDONS.md` is updated and existing addons still load
- [ ] If it touches native calls: ran `tests/sim/run_sim.sh` (or say why not)

> **Note:** Thanks for contributing! PRs are reviewed and merged in batches before releases, so no worries if you don't get an immediate reply—every PR gets read.
