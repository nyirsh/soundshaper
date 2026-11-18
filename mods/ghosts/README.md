# Ghost

Races a ghost while you play a level: a ring that follows an earlier run, with who played it and what on over it ("turecross321 (PS Vita)"). It uses the runs [Recordings](../recordings) has, and needs nothing else of the Replays mod.

## Choosing what to compare to

On a level's loading screen, the top says (while it loads, and once it waits for Accept, when the editor's arrows are around the choice):

```
Comparing to
My best
1:23.45 - 17 Nov 2026
```

Once it waits for Accept, the D-pad (or the left stick, or the arrow keys) left and right change it:

- **My best**: the best run of the level that Recording has (more notes first, then the shorter time, as the leaderboards rank). Recording has the runs you saved (with [Replays](../replays)) and the one you finished last, so a best you didn't save is gone once you finish a worse run of it, or the game is closed.
- **Latest run**: the run you finished last (saved or not), or the newest saved one if you haven't finished the level since the game started.
- **None**: no ghost.

While the level loads it shows the run's time and date too, but without the arrows: the game is busy then and the buttons only get through now and then, so it can be changed once the level has loaded (when it says Press Accept). The line under shows the run's time and when it was played, or says there's none yet. The choice stays while the game runs. Where a mod skips the loading screen (`DONT_PRESS_X`), there's nothing to choose on, and the last choice is used.

## In the pause menu

The pause menu is made taller (by a button), and a full-size button under the time says the same, "Comparing to:" and the choice between the editor's arrows (and "(no run)" when there's none), so it can be changed in the middle of a level; the ghost changes at once. The menu is moved with the stick, so it works as the editor's BPM does: **Up** from Resume, Retry, Replays or Exit selects it, **Left** and **Right** change it, **Down** goes back to Retry (and **Up** on to the leaderboard button, where there is one), and **X** (or a touch) goes to the next. It isn't there in the editor's or the tutorials' pause menus.

## The ghost

- A faint disc and a solid ring, with a label over it: what run it is (**PB** or **Latest**; a source that gives several can name each, "#1", "#2"... with a `ghostTag` on the run), the PSN ID that played the run, and the platform it was played on (`MODCORE_GetPlatformName`), or "You" if the run has no ID.
- It follows the level's play timer: it restarts when you restart the level, and the choice is read again then (so "Latest run" is the run you just finished).
- It stays when you die (the run goes on). It's hidden while you spawn the first time or have won, while its run is dead, and once its run is over. It's fainter when it's within a cell of you.
- It doesn't touch the level or the recording: enemies follow you, and your runs are recorded as always.

## While watching a replay

[Replays](../replays) and the ghost work together: the ghost follows another run while a replay plays (by the replay's time, so it waits when the replay is paused), and the run being replayed is never a ghost of itself, so "My best" is then the best of your *other* runs. A replay started from a menu loads its level first, so you can choose what to compare to on the "Press X" screen before it starts. One started from inside the level (the pause menu's or the win screen's Replays) has no loading screen of its own, so the ghost mod shows one: the level stops, and a look-alike of the game's loading screen (its picture and tip, "Press X To Continue", and the choice with its arrows) waits for Accept; then the replay starts. Left and right change the choice there, X starts the replay and Circle goes back without it. (The loading screen is read as the keys are held, not through the level's key events, as the level isn't loading: the game's own loading screen can't be brought back to a level that's running.)

## For other mods

The choices are *sources*, and each gives a list of runs, so more than one ghost can follow at once, and runs that came from other players (named by their `player` and `platform`) get a label of their own, one line higher each.

```
GHOST_AddSource("world-record", "World record", function(key) {
    // key: RECORDING_GetCurrentKey() of the level
    local list = {};
    list[0] = fetchedReplay; // a table from 0: replays, or entries of RECORDING_ListRuns
    return list;
}, "WR"); // "WR": what its ghosts are called, before their names
```

## Files

| File | |
| --- | --- |
| `SoundShaper/Mods/ghosts/Main.gm` | The sources, the ghosts and their drawing, and the loading screen for a replay; loaded by [Mod core](../mod-core). |
| `SoundShaper/Mods/ghosts/Gate.gm` | A process that pauses the game while that loading screen waits (as Replays' does for a paused replay). |
| `Platformer/PauseProcessBase.gm.edit` | Two lines in the pause menu's script: make it taller, and add the choice under the time. |
| `Platformer/Main.gm.edit` | Four lines in the level's script: the choice on the loading screen (while it loads, and when it waits), left and right, and where the ghosts are drawn. |

Not tested on a console yet: the choice's place on the loading screen (`TOP` in `drawLoadScreen`) and the ghost's look are set by eye.
