# Changelog

Each version's section is its release's notes: CI publishes the version in `VERSION` with its section here (`tools/release.py`).

## 2.1

- The SOUND SHAPER start screen is the same on every console, and the game shows it itself: after its own first screens and just before the menu, for 3 seconds or until **X** is pressed. It now shows on the Vita and the PS3 too; on the PS4 and the PS5 it was before the Sony screen. Install your mods again to get it
- On the PS4 and the PS5, use it with the SoundShaper plugin 1.2.0 or the payload 1.2: older ones count the start screen as one more mod in their message

## 2.0

- A new look, the same on every console: mods by category, a switch for each, the selected mod's card with its screenshot beside the list, and how many changes there are to install. **L** / **R** change category, **Square** updates a mod (it was **R**), **SELECT** opens a menu to refresh or to change the game's version (which was **Square**), and up and down repeat while held
- PS4 support: SoundShaper for the PS4 (`soundshaper-ps4.pkg`), the same app as the others, for CUSA00090, CUSA00040, CUSA00154 and CUSA00175. Mods go in `/data/soundshaper/mods/` and are installed into `/data/soundshaper/psarcs/<title ID>/` for the SoundShaper plugin (1.1.0), which also gives the app the game's scripts
- PS5 support: SoundShaper as a PS5 app of its own (`soundshaper-ps5.zip`, a folder for `/data/homebrew/` that ShadowMountPlus puts on the home screen), for the PS4's game, with the same folders as on the PS4 and the SoundShaper payload (1.1). It is under the GPL, version 3
- The SOUND SHAPER start screen: with mods installed for a patched game, SoundShaper also writes `patch_data003.psarc`, with a picture to show before the game's own first screens. It is no mod, so it is in no list and no count, and it is deleted once no mods are installed. The PS4 and the PS5 show it (plugin 1.1.0, payload 1.1); on the Vita and the PS3 nothing does yet
- New pictures on every console, with the logo redrawn to be sharp at any size (`shared/art/draw.swift` draws them all)
- Mods for a patched game always go in `patch_data002.psarc`, in place of any other archive with that name
- Archives keep their files and names the way the game's own do, as the PS4's game needs
- A mod not made for the console says which console that is
- `make ps4` and `make ps5` and their commands, and `make preview` to see the PS4's screens on a computer

## 1.60

- PS3 support: SoundShaper for the PS3 (`soundshaper.pkg`), the same app as the Vita's, for NPUA80543, NPEA00289, NPJA00081 and NPHA80210. Mods go in `/dev_hdd0/soundshaper/` and are installed into `/dev_hdd0/rePatch/<title ID>/` for r3patch
- The server is set in `config.json` in the mods folder, made with sound.ture.fish on the first launch
- The PS3 lists only mods made for `ps3`, gets the server's PS3 mods, and says `"platform": "ps3"` in `mods.json`
- Both consoles' apps build from one repository (`make`, `make psv`, `make ps3`), with tools to put the app and the mods on the consoles (`make psv upload-app`, `make ps3 mods` and the like)

## 1.50

- Implement downloading from server

## 1.41

- Add repositoryUrl to mod.json

## 1.4

- Add support for changelog and images

## 1.3

- New mod.json and mods.json format

## 1.2

- Sped up patching speed

## 1.1

- repatch does not interfere with re-modding a game version

## 1.0

- little addition to the readme
