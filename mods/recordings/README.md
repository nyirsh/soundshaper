# Recording

A library mod for other mods. It records each run of a level you play, and gives other mods what they need to keep runs, show them as ghosts or play them back as replays: the runs, a reader for them, and the level they are of. It keeps the runs that are saved (below), but shows and plays nothing itself (that's for mods such as [Replays](../replays)). Its script is loaded by [Mod core](../mod-core); it edits one game file (the car's, to put when a car explodes in a run).

A mod that uses it lists it in its `mod.json`:

```json
"dependencies": ["recordings"]
```

## What it records

A run starts when the play timer starts (spawning, or restarting the level), and ends when you win. Leaving the level, or restarting it, drops the run. Campaign levels and community levels (online or downloaded) are recorded. Levels in the editor and the tutorials aren't, and neither are runs longer than 200 minutes. Runs played with a cheat are recorded too, with `cheated = true` on the replay.

Only the player is recorded: where it is every 50 ms of play time (where it was at that moment, between the frames around it, so the frame rate doesn't matter), and whether it is dead, sticky, in a vehicle, held by something (a pipe, an elevator) or has won. Each position is a step from the one before, in 1/16 of a grid cell. A step of up to 30 (almost two cells) in x and y takes two characters, and a bigger one, such as a respawn, takes seven. That makes about 40 bytes a second, 2.4 KB a minute, kept as a string in pieces of 512 characters while it records. So a run takes no more memory than its own string, and finishing one copies it only a few times.

Between the samples are events, each at the frame it happened (to the ms, not to the 50 ms sample), 5 characters each:

- **Notes**: each note you get, and each one you lose (dying before a checkpoint puts the notes back that you got since it), by its index in the level's notes (`Platformer_Main.notePlants`). The notes are looked at only when the stats' note count changes, when you respawn, and at the start and end of the run, not every frame. A replay can then take and give back the same notes at the same moments, whether or not its player touches them.
- **Frame rate**: the frames a second (over half a second), when it changes by 2 or more. Dropped frames play out a little differently, as the game moves things by each frame's time, so a replay can show where they were.
- **Music**: the level's step count (`stepForever`, the steps since it started), every 32 steps, so a replay can keep its music in step.
- **Inputs**: what you press, each time it changes: the direction you push (in 32 steps around, and how far in 8), and whether jump and stick are held. That's all the player reads of the controls, so a replay can play the level again with them.
- **What it's stuck to**: where the player is on the thing it's hanging on (with its spikes), each time that changes by 1/8 of a cell, up to 4 cells from its middle (farther, such as on a big ground, counts as stuck to nothing: that doesn't move). A replay can keep its player on the thing where yours was, should the thing be somewhere else than it was.

### Why the level isn't recorded

A level doesn't play the same way twice. Restarting it sets up every entity again (`configure`), but not the music, which keeps going: most things move to it (110 of the 173 entity scripts), so after a restart they are somewhere else in their cycle. Much of it is random (`GameSystem.getRandom*`, which scripts can't seed), and the physics goes by each frame's time. Recording every entity would take many times the memory and still not bring back their state.

So a replay is the player's run, and what's needed to set the level up close to how it was: where the music was when the run started (the replay's `music`: the sequencer's step, how long till its next one, and all of the level's step counters, which things like cannons go by), and the music events to keep it in step.

A run should start with nothing shot out, as it does after a level's start and the pause menu's Retry (opening the pause menu clears what cannons have shot, such as Rowdy Cloudy's platforms): those can't be brought back by a replay. A mod that restarts the level otherwise should clear them too (`Platformer_Main.destroyBullets()`), as Quick restart does. Something random can still be somewhere else, so a replay should go by its own record of deaths, notes and the win rather than what its player touches.

The inputs alone don't play out the same way twice either, for the same reasons, so a replay needs the path too: it plays the inputs, and keeps the player on the path. Only with the inputs does the level react to a replay as it did to you: enemies that speed up when you stand on them (only when the player is sticking to them), pipes (only when you push into them), bounce pads (only when the player really lands on them).

## Saved runs

A mod asks for a run to be saved (`RECORDING_SaveRun`), lists the saved ones and loads them; the files are kept here, so that a mod that only shows a ghost, say, needs no more than this one.

Each saved run is a file of its own in the savedata (`recording_<id>.json.z`, compressed: a minute is a few KB), and `recording_index.json.z` lists them, with what a list shows of each (so no file is read to show one), and your best run of each level (for "new best"), saved or not. They are written along with the next save the game makes itself, as the game can't make two saves at once (a save of this mod's own could make one of the game's fail). If the game hasn't saved by then, they're saved on their own: half a second after a run is saved or deleted, 4 seconds after a win (so not over the win screen's own save). No run is saved when the savedata has less than 256 KB left. The Mods list shows how saving went, as this mod's status.

The run you last finished is kept (in memory, about 25 KB a 5-minute run) till you finish another, with `.pb` set when it's your best of the level, and then `.previousBest` too: the best run there was before it (a copy, saved with the run, if that one was still there). Giving up a run (`RECORDING_SnapshotRun`) can be kept as an unfinished one (`RECORDING_KeepUnfinished`): the level's latest is the one that stays.

## Settings

In Mods, then Mod settings, then Recording:

- **Record runs**: on by default. Off, no new runs are recorded.
- **Samples per second**: how often your position is recorded (20 by default, 10 to 50). A run is read back at the rate it was recorded with.
- **Longest run (minutes)**: a longer run stops being recorded (200 by default, 1 to 200).
- **Automatically save**: which finished runs are saved without asking: **Personal bests**, **All completed runs**, **All runs** (also the ones you leave or restart, kept as the level's unfinished run) or **No runs**; the default is All completed runs. Other mods can still save runs with `RECORDING_SaveRun`.
- **Saved runs**: how many runs are saved, on how many levels, and how much space they take.
- **Remove all saved runs**: press it twice. Your best times are kept.

## Functions

| Function | |
| --- | --- |
| `RECORDING_GetLevelKey(levelData)` | The key of a level's runs, from its level data (`SAVEDATAHELPER_GetLevelData()`): `"c:"` and its version for a community level, so a level that is changed starts again, or `"a:<album>/<file>"` for a campaign level. `null` for anything else. |
| `RECORDING_GetCurrentKey()` | The key of the level being played. |
| `RECORDING_Reader(replay)` | A reader for a replay (see below), or `null` if it isn't one. |
| `RECORDING_IsBetter(a, b)` | Whether run `a` is better than `b`. Each can be a replay or `{ time, notes }`, and `null` is no run. |
| `RECORDING_AddRunListener(fn)` | Calls `fn(replay)` each time you finish a level, with that run, whether it is your best or not. |
| `RECORDING_IsRecording()` | Whether a run is being recorded. |
| `RECORDING_GetRecording()` | The run being recorded, `{ key, level, mode, encoder }`, or `null`. `encoder.getData()` is its samples so far. |
| `RECORDING_SetBlocked(name, blocked)` | Stops runs being recorded while `blocked` is `true`, for whoever `name` is (use your mod's id), e.g. while your mod plays a replay, so it isn't recorded as a run of yours. The run being recorded is dropped. Recording starts again at the next run once nobody blocks it. |
| `RECORDING_SaveRun(replay)` | Saves a run (from `RECORDING_AddRunListener`, or a snapshot) with the game's next save; it has `.savedID` after. Returns its entry (below), or `null` when there's no room. Not again if it's saved already. |
| `RECORDING_KeepUnfinished(replay)` | Saves a run you're giving up (`RECORDING_SnapshotRun`'s, `.unfinished`) in place of the level's earlier one. |
| `RECORDING_DeleteRun(id)` | Deletes a saved run by its entry's id. `false` when there's none. |
| `RECORDING_ListRuns(key, levelID)` | The saved runs of that level (all of them for a `null` key), newest first, from 0, as entries: `{ id, file, key, level, time, notes, totalNotes, deaths, date, player, where }` (and `unfinished`). With a `levelID`, a community level's runs of its other versions too. Empty till the savedata is read. |
| `RECORDING_LoadRun(entry)` | A saved run (a replay, with `.savedID`), or `null` (not while the game saves). |
| `RECORDING_GetBest(key)` | The best run of that level you've finished (`{ time, notes }`), saved or not, or `null`. |
| `RECORDING_GetLastRun()` | The run you last finished, with `.pb`, `.prevBest` and `.savedID`, or `null`. |
| `RECORDING_IsUnsavedBest()` | Whether that run is your best of its level and isn't saved. |
| `RECORDING_FormatDate(ts)`, `RECORDING_DateNumber(ts)` | A run's `date` as `"17 Nov 2026"`, and as seconds. |
| `RECORDING_FormatTime(ms)` | `"1:23.45"`. |
| `RECORDING_PackInput(dir, perc, jump, stick)`, `RECORDING_UnpackInput(value)` | What you press, as an input event's value, and back. |

### Reading a replay

```
local reader = RECORDING_Reader(replay); // a replay from RECORDING_AddRunListener, or one you saved
// each frame:
if (reader.sampleAt(GameSystem.getMSSincePlayStart())) {
    // reader.x, reader.y: where the player was (world); reader.flags: RECORDING_FLAG_DEAD, _STICKY, _WON, _VEHICLE, _CONTROLLED
}
```

`sampleAt(ms)` gives the position between the two samples around that play time, and returns `false` once it is past the end (`x`, `y` and `flags` are then the last sample's). After it, `takeEvents(ms)` gives the events up to then that haven't been taken yet, in order, as `{ t, type, value }` (or `null` when there are none):

| `type` | `value` |
| --- | --- |
| `RECORDING_EVENT_NOTE_GOT` (0) | The note's index in `Platformer_Main.notePlants`. |
| `RECORDING_EVENT_NOTE_LOST` (1) | The same, for a note that is back in the level. |
| `RECORDING_EVENT_MUSIC` (2) | The steps since the level started (`Platformer_Main.stepForever`, modulo 4096), each time that's a multiple of 32. |
| `RECORDING_EVENT_INPUT` (3) | What you're pressing now: `RECORDING_UnpackInput(value)` gives `{ dir, perc, jump, stick }` (`dir` and `perc` as the player's `logicalDir` and `dirPerc`). |
| `RECORDING_EVENT_FPS` (5) | The frame rate now (frames a second, over the last half second). `RECORDING_FpsMeter()` measures it the same way. |
| `RECORDING_EVENT_FRAME` (6) | The frame rate over the last 200 ms (frames over the time they took, rounded to a whole number), each time it changes by 2 or more: a dropped frame shows, which a frame rate over a longer time hides. Runs have this instead of `RECORDING_EVENT_FPS` (5), which older ones have. |
| `RECORDING_EVENT_STICK` (4) | Where the player is on what it's stuck to: `RECORDING_UnpackStick(value)` gives it from the middle of that body (a `vector2D`, world units), or `null` when it's stuck to nothing. `RECORDING_GetStickBody(player)` is the body it's stuck to now. |
| `RECORDING_EVENT_PAD` (7) | The buttons a vehicle reads itself, as bits: R1 (1), L1 (2) and Square (4). A car turns in the air with R1 and L1, and boosts with Square. |
| `RECORDING_EVENT_EXPLODE` (8) | A car exploded (the player in it died). Always 0. A replay's car only explodes then. |
| `RECORDING_EVENT_ENTER_VEHICLE` (9) | The player got into a vehicle: its UID in the level (`getUID()`), modulo 4096. |
| `RECORDING_EVENT_EXIT_VEHICLE` (10) | The player got out of a vehicle (or was let go of): its UID, as above. |

Reading forwards is cheap: a reader never unpacks the whole run. Going back reads it again from the start, and gives the events again.

### Who the enemies follow

Enemies that follow the player go after `gameProcess.getPlayer()`, the real player. With a ghost drawn next to you, they keep following you. For a full replay, the replay's player has to be the real one, moved along the run with the controls off (as [Replays](../replays) does), for them to follow it.

### A replay

A table, which a mod can save as it is (it's what `GameMonkeyScript.saveTableToCompressedJsonSaveRequest` takes) or send to a server as JSON:

| Field | |
| --- | --- |
| `v` | The format: 1. |
| `key`, `level`, `mode` | The level's key, its name, and `"play"` or `"playOnline"`. |
| `time`, `notes`, `deaths` | The run's time (ms, as the win screen shows it), notes and deaths. |
| `totalNotes` | How many notes the level has. |
| `inputs` | 1 when it has input events (runs recorded before they were don't). |
| `music` | Where the music was when the run started, at play time `t`: the sequencer's `step`, `msTillNextStep`, `msPerStep` and `bpm`, and the level's step counters `step40`, `step80`, `step100` and `stepForever` (`Platformer_Main`'s), which cannons and such go by. And `anchorT`, `anchorF`: the play time of the run's first step, and the step count it brought, to line a replay's music up with to the frame. |
| `player` | Who played it: the PSN online ID (`RECORDING_GetPlayerName()`), or none. |
| `platform` | What it was played on (`MODCORE_GetPlatform()`: `"psvita"`, `"ps3"`, `"ps4"`, `"rpcs3"`, `"openegg"`). |
| `date`, `os` | When it was played (Unix time), and on what (`SYSTEM_GetOSID()`). |
| `ms`, `q` | A sample every `ms` ms (50), positions in 1/`q` of a grid cell (16). |
| `x`, `y`, `f`, `n` | The first sample's position (in those units), its flags, and how many samples there are. |
| `more` | When a run is long, the rest of its samples: `data` is cut into parts of about 100,000 characters (about 40 minutes at 20 a second), and `more` has the later ones as text, from 0, to be read after `data` as if they were one string. Without it, `data` is all of them. |
| `data` | The samples (the first part of them), as text: each character is one of `0-9`, `A-Z`, `a-z`, `-` and `_`, its value its place in that list (0 to 63). |

`data` is a series of:

| Characters | |
| --- | --- |
| `0..60`, `0..60` | A sample: a step of the first minus 30 in x, the second minus 30 in y. |
| `61`, then 6 | A sample with a big step: 3 characters for x, then 3 for y, each 18 bits (the first character highest), minus 131072. |
| `62`, then 1 | The flags change to that value, from the next sample on. |
| `63`, then 4 | An event: its type; when, in ms after the sample before it (0 to 63); and its value, in 2 (12 bits, the first character highest). |

The first sample's step is from `x` and `y`, so it is 0, 0 (`UU`). `data` is safe in JSON and in URLs as it is, for sending runs to a server.
