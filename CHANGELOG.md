# Changelog

Each version's section is its release's notes: CI publishes the version in `VERSION` with its section here (`tools/release.py`).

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
