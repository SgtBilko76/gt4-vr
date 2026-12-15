# Contributing

**Forks are welcome.** The code is MIT licensed: fork it, change it, take what you like.

If you make something good (a fix, more speed, a mod, wheel support, easier setup), please let me know so I can try it and maybe bring it into the main repo:

- open a pull request,
- fill in the [fork/mod form](https://github.com/SgtBilko76/gt4-vr/issues/new) with a link to your fork or branch, or
- post it in the [Discord](https://discord.gg/yjPzAPBn6z) (#dev-chat), or message **SgtBilko76** there.

## Rules for pull requests and forks

- **No game content, ever:** no files from the disc, no `gt4.exe` builds, nothing from `GT4\generated`, `GT4\spu` or `GT4\src\gen`, no firmware, no keys. Everyone builds from their own copy.
- Changes to ps2-web-recomp go into `patches/ps2-web-recomp.patch`. Regenerate it from a ps2-web-recomp that the build scripts checked out, with `git -C ps2-web-recomp diff --output=../patches/ps2-web-recomp.patch`.
- Put a change that might not suit everyone behind an environment-variable switch, and say in a comment how to turn it off.
- Say how you tested: which release (SCUS-97328 or the Spec II 1.10 mod), your CPU and graphics card, and what you played.
- Game-code mods go in `GT4/mods/<name>/mod.json` (see [MODDING.md](MODDING.md)).

## Reports and ideas

Use the [issue forms](https://github.com/SgtBilko76/gt4-vr/issues/new/choose): a report of how it went, a problem, or an idea. Quick results and questions go in the [discussions](https://github.com/SgtBilko76/gt4-vr/discussions).