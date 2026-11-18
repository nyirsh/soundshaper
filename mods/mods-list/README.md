# Mods list

Adds **Mods** to the settings menu: one menu with a button for each installed mod: those with settings you can change first, then those with a status. Each has the mod's version, says whether it has a status and settings you can change ("Status + 2 settings available"). Above the list is what isn't about one mod: how many mods there are, how many custom entities they add, and what manages them.

**X** opens a mod's page: its version, author, description, status, what it needs and what needs it, the entities it adds, and the platforms it works on. If it has settings, they are under that: **left / right** change the chosen one (**X** changes it too, going round).

Mods add settings with [mod-core](../mod-core)'s settings API (`MODSETTINGS_Register`). Without this mod they still work, but the player has no page to change them in.

## Files

| File | |
| --- | --- |
| `SoundShaper/Mods/mods-list/Main.gm` | The menus. |
| `Platformer/MainMenu5/CreditsScreenBase.gm.edit` | Adds Mods to the settings menu. |
