# Replays

Shows the replays you save of your runs, and plays them back with the real player. It uses the runs that [Recordings](../recordings) records, and that mod keeps the saved ones. The replays stay on the console rather than syncing anywhere: it works signed in or not.

## Saving replays

Nothing is saved on its own: you save the runs you want to keep.

- **The win screen** has a replay button up by the heart, left of it and the flag, drawn as they are (a play triangle; where the heart would be, on a campaign level). It opens your run: its time, notes and deaths, when you played it, and whether it's a new best (more notes first, then a shorter time, as the leaderboards rank runs). Its buttons: **X Watch**, **Square Save**, **Triangle All replays** (the level's saved replays) and **Circle Back**. This works for any run, a best or not. A level name too long to stop short of the button goes on to a second line (and who made the level is moved down).
- **OK or Retry** on a new best you haven't saved asks first: **Square Save**, **X Don't save** or **Circle Back**.
- **While watching** a replay that isn't saved, **Square** saves it.

The run you last finished is kept (in memory, about 25 KB a 5-minute run) till you finish another one, so you can watch it and save it from the win screen.

[Recordings](../recordings) saves them (`RECORDING_SaveRun`, `RECORDING_DeleteRun`, `RECORDING_ListRuns`: see its README, which says how and when): this mod only asks it to, from the menus.

The Mods list shows how saving went, as this mod's status.

## Finding replays

- **The pause menu**: the round play button up by the heart (the same as on the win screen): the run you're in the middle of (**Watch**, **Save** or **Remove** it) and **All replays** of the level.
- **A level's leaderboard** (a community level's popup, or a campaign level's leaderboard): **Square Replays** among the leaderboard's buttons, with [Leaderboard refresh](../leaderboard-refresh) (Prev, Refresh, Next, Replays); without it, under the popup.
- **The campaign screen**: **R Replays**, over the leaderboard's button: the chosen level's (this works offline too).
- **The settings menu**: **Replays**: all of them, of every level.

A list shows each replay's time, notes and date (and level, in the list of all of them), newest first. Up and down choose one; **X Watch**, **Triangle Delete** (it asks first) and **Circle Back**. A run played with a cheat is kept too, and its panel says "(cheated)" after the date; it still posts no score.

Watching one in its level plays it there (restarting it). From a menu, its level is loaded first (and not restarted again: it's fresh): a campaign level, or a community level you've downloaded (the same version). A community level that isn't downloaded is loaded from the server when you're online (as Play does), or is watched from its Community popup's Replays; offline, it needs to be downloaded (the same version).

## Watching

With [Ghosts](../ghosts) installed, watching a replay from inside its level (the pause menu or the win screen) shows a loading screen first, where the run to compare to is chosen: Accept starts the replay.

The level is restarted, and the replay is the real player playing it again, with what you pressed in the run (the direction, jump and stick); your own controls do nothing meanwhile. So the level goes by it as it did by you: enemies that follow the player follow it, enemies you stood on carry it, pipes take it, bounce pads bounce it, and it opens doors, presses buttons and reaches checkpoints. What holds the player (swings, vehicles, Colin's tongue...) goes by presses of its own, so the run's jump and stick presses go to that too, and yours don't. If something still holds the player half a second after the run's was let go, it lets go.

A level doesn't play the same way twice (much of it is random, and the physics goes by each frame's time), so the player is kept on the run's path: nudged back when it's more than 0.15 cells off, and put back on it when it's more than 1.5 cells off (not while it's spawning, dead, or something has it: a pipe, a vehicle). While it's stuck to something that moves, it isn't kept on the path at all: the thing carries it, as it carried you. Not all of a level moves to the music, and in a row of platforms it can be on another one than yours was, so the path would pull it off. Once it's off, it's pulled back to the path. It can't be killed but when the run died: then it's killed as the game kills you, and respawns as you do. It gets and loses notes when the run did. The music is put back where it was when the run started, with all of the level's step counters (cannons go by them), and on the replay's first step it's lined up with the run's to the frame. Whenever it's 2 steps off after that, it's put back in step. So what moves to the music, such as shot out platforms, is where it was.

While it plays (and while paused, under the pause menu's dark background), a panel at the top right shows:

- whose run it is ("<PSN ID>'s run"), and **Not saved** if it isn't; and what the run is pressing: the stick (the dot goes as far as it was pushed), R and X, lit while held (all the player reads of the controls);
- when it was played, and what on, with the run's frame rate at that moment of it ("PS Vita - 60 fps": the slowest frame of the last fifth of a second, so a dropped frame shows, and the number goes orange while it does; runs from before that have the frame rate over half a second; dropped frames play out a little differently);
- a timeline with a mark for each note the run got, and the time out of the run's;
- with [Ghosts](../ghosts) installed, a row under it over the panel's whole width, "Comparing to  < Your best run >": what to compare to, changed with the D-pad (or the left stick or arrow keys) left and right while it plays;
- its buttons: **Circle Back**, **Square Save** (when it isn't saved), **Triangle Delete** (when it is; it asks first), **R Restart** (R1 off the Vita: plays it again from the start), **L Hide** (L1 off the Vita: fades the panel out, and in again; a replay starts with it shown) and **X Pause** (the level, its physics and its music stop, as they do for the pause menu, and the replay's time with them; X plays it on. The game's own play timer keeps counting then, as it does under the pause menu: Speedrun timer shows the replay's time instead while one plays, which stands still, once the panel is hidden: the panel has it).

It fades when the player is behind it. It's drawn in a list of its own: a long level's marks overflowed the game's, which could crash it. Your presses don't reach the player meanwhile: it gets the run's.

With Quick restart, Circle goes back from a replay rather than restarting.

A replay wins nothing: touching the goal doesn't win (no win screen, no record posted, no level completed, no trophy), and it isn't recorded as a run of yours. When it ends, the player is held where the run ended (a finish line in the air doesn't let it fall), and the panel stays, so you can save it or watch it again: **Circle Back** goes back to where it was watched from: the menu (from the menus' lists); the win screen of the run you last finished (from the win screen: the level is put back as it was when you won, with its notes, time and deaths, and nothing is posted or saved again); or the level, restarted, with its pause menu open (from the pause menu).

What the run was played on comes from [Mod core](../mod-core)'s `MODCORE_GetPlatform()`: the installer says it in `mods.json` (SoundShaper says `psvita`; RPCS3 and OpenEgg installers should say theirs, as the game can't tell them from a PS3).

A run recorded before inputs were (by an older version of Recording) is played the old way: the player is moved along its path, so the level doesn't react to it as well. Its log says each time the player had to be put back on the path, and, when the replay ends, how often, how far it drifted, and for how long it rode things that move.

Vehicles read R1, L1 and Square from the controller themselves (a car turns in the air with R1 and L1, and boosts with Square): those are recorded while in a vehicle (new in recordings from now on), and a vehicle gets the run's while a replay plays. When the run gets out of a vehicle, the vehicle lets go of the player. The player is put back on the path once it's out. A car is moved back to the path too (body and wheels together). The run records when a car explodes, and a replay's car only explodes then: it may land differently from yours, and an exploding car that lands upside down would otherwise blow up when yours didn't (recordings from before this have no explosions in them, so their cars never explode).

## Files

| File | |
| --- | --- |
| `SoundShaper/Mods/replays/Main.gm` | Saving replays and playing them back, and the panel; loaded by [Mod core](../mod-core). |
| `SoundShaper/Mods/replays/UI.gm` | The popups, the lists and the buttons in the game's menus. |
| `SoundShaper/Mods/replays/Pause.gm` | A process that pauses the game, for a paused replay. |
| `Platformer/PauseProcessBase.gm.edit` | Adds the round play button to the pause menu. |
| `Platformer/WinScreenProcessBase.gm.edit` | Adds the replay button to the win screen. |
| `Platformer/CommunityLevelInfoPopupTableBase.gm.edit` | Adds Square Replays to the community level popup. |
| `Platformer/MainMenu5/CampaignScreenSidePanel.gm.edit` | Adds R Replays to the campaign screen. |
| `Platformer/MainMenu5/CreditsScreenBase.gm.edit` | Adds Replays to the settings menu (and fits more than five buttons in it). |
| `Platformer/Main.gm.edit` | Draws the replay's panels with the level's overlays. |

## Functions

For other mods (`RECORDING_ListRuns`, `RECORDING_GetBest` and `RECORDING_GetLastRun` give what's saved):

| Function | |
| --- | --- |
| `REPLAYS_ShowList(key, level, context)` | Opens the list of a level's saved replays (or all of them, for a `null` key). |
| `REPLAYS_WatchReplay(replay, context)` | Plays a replay: in its level, or loading it first. |
| `REPLAYS_Watch(replay, context)` | Plays a replay of the level being played. |
| `REPLAYS_IsReplaying()` | Whether a replay is playing. |
| `REPLAYS_GetTime()` | How far the replay playing is, in ms (the run's time), or `null` when none is. |
| `REPLAYS_IsPanelShown()` | Whether the replay's panel is on screen (it hides with L). |
| `REPLAYS_StopReplay()` | Stops it and gives you the player back. |

**Giving up a run to watch a replay.** Opening a replay from the pause menu asks first: your progress on the current run will be lost. If you go on, that run is kept in Replays, tagged **Unfinished** (one a level: the latest). It plays up to where you gave up, and its panel says "(unfinished)". Going back to the win screen of your last run puts the level behind it where that run ended.

The pause menu has the win screen's round play button too (up by the heart): it opens the run you're in the middle of (**Current run**), with **Watch** (after asking: your progress is given up), **Save** (as unfinished; it's **Remove** once it's saved, which asks first) and **All replays**. The win screen's **Your run** popup has the same **Save** and **Remove**.

A community level's list of replays has those of its other versions too, tagged "Older version". Watching one (from anywhere) asks first: "Watch anyway" plays it on the version you have (the one you're in, the one whose popup you came from, or the downloaded one); it's marked "(older version)" while it plays, and may not play as it did.
