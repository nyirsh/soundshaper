# Testing the recording mod

`test-mod/Main.gm` is a mod of its own (not part of this one: the host leaves `tests/` out of a mod's files). It plays Hills n' Spills for five seconds, wins, and checks what the recording mod made: the run listener, the key, the time, the reader's samples and flags, going back, a snapshot of the run so far, and saving the run, listing it, loading it again and deleting it. It prints `RTEST: ok: ...` and `RTEST: FAIL: ...` lines, ending with `RTEST: done: N failed`.

It runs in headless OpenEgg, with no player and no screen. See `../../replays/tests/README.md` for how to build and run it (use this folder's `test-mod` instead of replays').

It can't test what needs a person: vehicles, deaths, and how the frame rate reads on a Vita. Those are tested by playing, with the Vita's log (`nc -kl 9999`).
