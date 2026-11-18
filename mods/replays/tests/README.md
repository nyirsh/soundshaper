# Testing the replays mod

Only a smoke test, in headless OpenEgg (no screen or player): it shows that the scripts load without syntax errors and that the main flows run. What looks right on screen, how a car drives and how it feels are tested on a Vita, with its log (`nc -kl 9999`).

The host leaves a mod's `tests/` folder out of the mod's files, so what's here doesn't go into the game.

## What's here

- `test-mod/Main.gm`: a mod of its own (`GTEST`). It plays Hills n' Spills for five seconds, wins, saves the run, goes to the menu, watches it from the replay list, pauses and plays it, goes back to the win screen, and visits the settings and campaign screens. It prints `GTEST: ...` lines.
- `harness.txt`: for OpenEgg's `GE3_HARNESS`: a screenshot (`shots/wNNN.ppm`, make the folder first) every 40 frames.

## Running it

You need OpenEgg (the `OpenEgg-Alpha-build1` folder with `game_data.psarc` and `patch_data001.psarc`) and the host built from this repository (`soundshaper-host`).

```
S=<a scratch folder>; O=<OpenEgg folder>
# the mods to test (the test mod is left out; it goes in by hand below)
mkdir -p $S/modset; for m in mod-core recording replays; do ln -sfn $PWD/mods/$m $S/modset/$m; done
cd $S && SOUNDSHAPER_ONLY_CHANGES=1 ./soundshaper-host $O/game_data.psarc $O/patch_data001.psarc $S/modset $S/patch_data002.psarc
# a copy of OpenEgg's data folder to run in
mkdir -p oe/root/SoundShaper/Mods/test; cp patch_data002.psarc oe/root/
cp <this folder>/test-mod/Main.gm oe/root/SoundShaper/Mods/test/Main.gm
cd oe && GE3_HEADLESS=1 GE3_STRICT=off GE3_HARNESS=<this folder>/harness.txt timeout 100 ./OpenEgg --force-data-root root > run.log
grep -a "syntax" run.log          # nothing
grep -a "GTEST:\|replays:" run.log
```

(`oe/` is a copy of the OpenEgg folder's executable and data, with its `root/` holding `game_data.psarc`, `patch_data001.psarc`, the built `patch_data002.psarc`, `mods.json` and the savedata. A run takes one to two minutes.) The test mod's script must be called `Main.gm`, in `SoundShaper/Mods/<id>/`, and the id must be in `oe/root/mods.json` (`{ "name": "Test", "id": "test", "version": 1 }` among its `mods`), as that's the list mod-core loads from.

Expect: no `syntax`, `replays: playing the replay of ...`, `replay finished`, `back to the win screen of your last run`. The test replay is far from the level's real path in OpenEgg (about 75 cells off), so `put back on the path` lines are normal there.
