# Mod core

A core mod for other mods. It reads the `mods.json` that SoundShaper adds to the game (the mods that were installed, in the order they were applied) and gives scripts functions to ask about it. It also lets a mod bring a script of its own, loaded when the game starts, without editing any game file, and set a status that the Mods list shows.

A mod that uses it lists it in its `mod.json`:

```json
"dependencies": ["mod-core"]
```

## A mod's own script

If a mod has a file at `SoundShaper/Mods/<its id>/Entry.gm`, it is loaded once the game is set up (right after `InitGame()`), if that mod is installed. Scripts load in the order the mods were applied, so a mod's script loads after the scripts of the mods it depends on.

```
mods/my-mod/
  mod.json
  SoundShaper/Mods/my-mod/Entry.gm
```

Because these scripts are new files rather than edits, any number of mods can have one without conflicting.

## Functions

| Function | |
| --- | --- |
| `MODCORE_GetAll()` | The installed mods' entries, from index 0, in the order they were applied. Empty if there are none. |
| `MODCORE_GetCount()` | How many there are. |
| `MODCORE_Get(id)` | That mod's entry, or `null` if it isn't installed. |
| `MODCORE_IsInstalled(id)` | Whether it is installed. |
| `MODCORE_GetGeneratedBy()` | What wrote `mods.json` (e.g. `"SoundShaper 1.30"`), or `null`. |
| `MODCORE_GetList()` | The whole of `mods.json` as SoundShaper wrote it, or `null` if there is none. |
| `MODCORE_GetPlatform()` | The platform the game runs on, as `mod.json`'s `platforms` name them: `"psvita"`, `"ps3"`, `"ps4"`, `"rpcs3"` or `"openegg"`. The installer says it in `mods.json`'s `"platform"` (only it can tell RPCS3 and OpenEgg from a PS3, as they run the PS3's scripts); without that, it's the console the game says it is. |
| `MODCORE_GetPlatformName(platform)` | A platform for people (`"PS Vita"`, `"RPCS3"`...): that one, or the game's for `null`. |

An entry has the mod's `name`, `id`, `version`, `author`, `description`, `category`, `platforms`, `entities` and `dependencies`, as in its `mod.json`. A `mods.json` from an older SoundShaper may not have all of them, so check with `?` first.

`mods.json` is read once, the first time any function is called. It doesn't change while the game runs.

```
if (MODCORE_IsInstalled("quick-restart")) {
    local m = MODCORE_Get("quick-restart");
    GameSystem.trace("quick restart version ", m.version);
}
```

## Status

A mod can say how it's doing in one short line, which the [Mods list](../mods-list) shows under it as "Status: …". A mod sets only its own, whenever it likes, and `null` clears it:

| Function | |
| --- | --- |
| `MODCORE_SetStatus(id, text)` | Sets that mod's status. Use its own id. Each change is also logged, as `MODCORE_Log` does. |
| `MODCORE_GetStatus(id)` | That mod's status, or `null` if it has none. |
| `MODCORE_Log(id, text)` | Logs `<id>: <text>` with both `GameSystem.trace` and `print`. Only `print` reaches RPCS3's `TTY.log`, so log with this (or `print`) to see a mod's log there. |

```
MODCORE_SetStatus("my-mod", "Connected");
```

The Mods list shows statuses as they are when it's opened.
