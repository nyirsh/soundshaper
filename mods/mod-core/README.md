# Mod core

A core mod for other mods. It reads the `mods.json` that SoundShaper adds to the game (the mods that were installed, in the order they were applied) and gives scripts functions to ask about it. It also lets a mod bring a script of its own, loaded when the game starts, without editing any game file, and set a status that the Mods list shows, and register settings the player can change.

A mod that uses it lists it in its `mod.json`:

```json
"dependencies": ["mod-core"]
```

## A mod's own script

If a mod has a file at `SoundShaper/Mods/<its id>/Main.gm`, it is loaded once the game is set up (right after `InitGame()`), if that mod is installed. Scripts load in the order the mods were applied, so a mod's script loads after the scripts of the mods it depends on.

```
mods/my-mod/
  mod.json
  SoundShaper/Mods/my-mod/Main.gm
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

The Mods menu shows statuses as they are when it's opened.

## Settings

A mod registers its settings in its script (`SoundShaper/Mods/<id>/Main.gm`). The player changes them in Mods, on the mod's page, from the [Mods list](../mods-list), and they are saved in the savedata (`modsettings.json.z`):

```
MODSETTINGS_Register("my-mod", {
    { id = "enabled", name = "Enabled", type = "toggle", defaultValue = true,
      description = "Turns it all on or off.",
      onChange = function(value) { MYMOD_SetEnabled(value); } },
    { id = "volume", name = "Volume", type = "number", defaultValue = 5, min = 0, max = 10, step = 1 },
    { id = "mode", name = "Mode", type = "choice", options = { "Easy", "Normal", "Hard" }, defaultValue = "Normal" },
});

if (MODSETTINGS_Get("my-mod", "enabled")) { ... }
```

| Function | |
| --- | --- |
| `MODSETTINGS_Register(modId, settings, title)` | Registers a mod's settings (from 0). `title` is what its page is called; its name in `mods.json` when not given. Registering again replaces them. |
| `MODSETTINGS_Get(modId, id)` | The setting's value: what the player chose, or its default. |
| `MODSETTINGS_Set(modId, id, value)` | Changes it from a script. It is saved, and `onChange` runs if the value is another. |

A setting has:

| Field | |
| --- | --- |
| `id` | Its key. |
| `name` | What it is called in the menu. |
| `type` | `"toggle"` (true or false; the default), `"choice"` or `"number"`. |
| `defaultValue` | Its value until the player changes it. A toggle is `false`, a choice its first option, a number its `min`, when not given. |
| `description` | A line shown under the list while it is chosen. |
| `onChange` | Called, as a method of the setting, with the new value. |
| `options` | For a choice: its options, from 0 (text or numbers). The value is the option itself. |
| `min`, `max`, `step` | For a number: 0, 100 and 1 when not given. |

Two more types hold no value, for the page to say or do something: `"info"` is a line of text, and `"button"` is one the player can press (accept). Both have `text`, a function that returns what is shown beside the name each time it is drawn, and a button has `onPress`.

```
{ id = "clear", name = "Clear", type = "button", onPress = function() { MYMOD_Clear(); } },
{ id = "count", name = "Items", type = "info", text = function() { return "" + MYMOD_Count(); } },
```

A value that isn't one the setting allows (a choice that was removed, a number out of range) is read as the nearest one, or the default.
