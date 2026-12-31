# SoundShaper

Mods for Sound Shapes on the PS Vita, the PS3, the PS4 and the PS5, installed with [rePatch](https://github.com/dots-tb/rePatch-reDux0) on the Vita, [r3patch](https://gitlab.com/nyirsh/r3patch) on the PS3, and the SoundShaper [plugin](https://gitlab.com/soundshaper/soundshaper-ps4-plugin) on the PS4 or [payload](https://gitlab.com/soundshaper/soundshaper-payload-ps5) on the PS5.

| Console | Package | Mods folder | Installed into | Needs |
| --- | --- | --- | --- | --- |
| PS Vita | `soundshaper.vpk` | `ux0:data/soundshaper/` | `ux0:rePatch/<title ID>/` | HENkaku with unsafe homebrew enabled, rePatch |
| PS3 | `soundshaper.pkg` | `/dev_hdd0/soundshaper/` | `/dev_hdd0/rePatch/<title ID>/` | CFW (or PS3HEN), r3patch |
| PS4 | `soundshaper-ps4.pkg` | `/data/soundshaper/mods/` | `/data/soundshaper/psarcs/<title ID>/` | GoldHEN, the SoundShaper plugin 1.2.0 |
| PS5 | `soundshaper-ps5.zip` | `/data/soundshaper/mods/` | `/data/soundshaper/psarcs/<title ID>/` | ShadowMountPlus, the SoundShaper payload 1.2 |

They are all the same app, with the same screens and buttons; below, the Vita's paths stand for all of them (see the table for the others').

## Table of contents

- [Installation](#installation)
  - [Step 1 - Download the app](#step-1---download-the-app)
  - [Step 2 - PS Vita](#step-2---ps-vita)
  - [Step 2 - PS3](#step-2---ps3)
  - [Step 2 - PS4](#step-2---ps4)
  - [Step 2 - PS5](#step-2---ps5)
  - [Step 3 - Install your first mods](#step-3---install-your-first-mods)
  - [Adding mods by hand](#adding-mods-by-hand)
  - [Updating](#updating)
  - [Uninstalling](#uninstalling)
- [How it works](#how-it-works)
  - [On the PS4 and the PS5](#on-the-ps4-and-the-ps5)
- [Using it](#using-it)
  - [Mods from the server](#mods-from-the-server)
- [Mods](#mods)
  - [`mod.json`](#modjson)
  - [`.edit` files](#edit-files)
- [Building](#building)
  - [CI and releases](#ci-and-releases)
  - [On the consoles](#on-the-consoles)

## Installation

Only the app is installed here. The table above says what else each console needs, and each of those has its own instructions: set it up first, and check that the game starts with it.

The steps copy files to the console with an FTP client on your computer, such as [FileZilla](https://filezilla-project.org/). The console and the computer have to be on the same network. A USB stick works too where it's mentioned.

### Step 1 - Download the app

Take your console's file from the [latest release](https://gitlab.com/soundshaper/soundshaper/-/releases/permalink/latest):

| Console | File |
| --- | --- |
| PS Vita | `soundshaper.vpk` |
| PS3 | `soundshaper.pkg` |
| PS4 | `soundshaper-ps4.pkg` |
| PS5 | `soundshaper-ps5.zip` |

Then go to your console below.

### Step 2 - PS Vita

1. In HENkaku's settings, turn on **Enable Unsafe Homebrew**.
2. Open VitaShell and press **SELECT**. It shows an address and a port, usually `1337`: connect your FTP client to them, with no user name or password.
3. Copy `soundshaper.vpk` anywhere in `ux0:`, such as `ux0:data/`.
4. Stop the FTP server, find the file in VitaShell, press **X** on it and confirm, also when it warns about unsafe homebrew.
5. SoundShaper is on the home screen. You can delete the `.vpk`.

### Step 2 - PS3

1. Copy `soundshaper.pkg` to the root of a USB stick formatted as FAT32, or to `/dev_hdd0/packages/` over FTP (webMAN MOD has a server, on port `21`).
2. With PS3HEN, enable HEN.
3. On the XMB, open **Game > Package Manager > Install Package Files** and pick it.
4. SoundShaper is in the Game column.

### Step 2 - PS4

1. Load GoldHEN and turn on its FTP server (port `2121`).
2. Copy `soundshaper-ps4.pkg` to `/data/pkg/` over FTP (create the folder if it isn't there), or to the root of a USB stick formatted as exFAT.
3. On the PS4, open **Settings > Debug Settings > Game > Package Installer** and pick it.
4. SoundShaper is on the home screen.

### Step 2 - PS5

Don't install `soundshaper-ps4.pkg` on a PS5: it is for the PS4 only, and crashes the console.

1. Unzip `soundshaper-ps5.zip` on your computer. Inside is a folder named `PPSA77428`.
2. Start an FTP server on the PS5, such as [ftpsrv](https://github.com/ps5-payload-dev/ftpsrv) (port `2121`), and copy that whole folder to `/data/homebrew/`, so that there is a `/data/homebrew/PPSA77428/eboot.bin`.
3. Start [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus), and SoundShaper is on the home screen after a moment. It has to be running whenever you open SoundShaper, as it is also what gives the app `/data`.

### Step 3 - Install your first mods

1. On the PS4 and the PS5, start Sound Shapes once with the plugin or the payload, wait for the message "Ready for mods", and close the game ([why](#on-the-ps4-and-the-ps5)).
2. Open SoundShaper. With the console online, it lists the mods on the server with a cloud: press **X** on one to download it. It is then turned on, with any other mods it needs.
3. Press **START** (**OPTIONS** on the PS4 and PS5) to install what is turned on.
4. Close SoundShaper and start the game.

[Using it](#using-it) has all the buttons.

### Adding mods by hand

For a mod that isn't on the server, or a console that isn't online:

1. Open SoundShaper once, so that it makes its mods folder.
2. Unzip the mod if it's in a zip. You need the folder that has `mod.json` directly inside of it.
3. Copy that folder into the mods folder over FTP:

   | Console | Mods folder | Example |
   | --- | --- | --- |
   | PS Vita | `ux0:data/soundshaper/` | `ux0:data/soundshaper/toast/mod.json` |
   | PS3 | `/dev_hdd0/soundshaper/` | `/dev_hdd0/soundshaper/toast/mod.json` |
   | PS4 and PS5 | `/data/soundshaper/mods/` | `/data/soundshaper/mods/toast/mod.json` |

4. In SoundShaper, press **SELECT** (the touch pad on the PS4 and PS5) and reload the mods folder, or close the app and open it again.
5. Turn the mod on with **X**, and any it needs. Then press **START** (**OPTIONS**), and start the game.

A mod with a red "!" can't be installed: its card says why.

### Updating

Install the new version over the old one, with the same steps. On the PS5, close SoundShaper first, then replace the folder `PPSA77428`. Your mods and settings stay, as they are in the mods folder.

### Uninstalling

1. In SoundShaper, turn off every mod and press **START** (**OPTIONS**). Do it for each version of the game you modded. The game is now as it was.
2. Delete SoundShaper from the home screen (the XMB on the PS3). On the PS5, delete `/data/homebrew/PPSA77428` too, or ShadowMountPlus puts it back.
3. To delete your mods too, delete the mods folder. On the PS4 and the PS5, delete only `/data/soundshaper/mods/`: the rest of `/data/soundshaper/` belongs to the plugin or the payload, with your account in it.

## How it works

### On the PS4 and the PS5

Only the game itself can read its files there, so the plugin helps:

1. Start Sound Shapes once with the plugin (on a PS5, with the payload running), and wait for the message "Ready for mods". The plugin has then copied the game's scripts to `/data/soundshaper/game/<title ID>/`, about 20 MB. It does so again after an update of the game.
2. Close the game and open SoundShaper.
3. Choose your mods, press OPTIONS, and start the game.

Mods can change the game's scripts and replace any file, but an `.edit` only works on scripts and settings, as sounds, pictures, fonts and packed levels are not copied.

<img src="screenshots/choose_mods.png" alt="Screenshot of SoundShaper" width="500"/>

SoundShaper reads the game's own archives (on the Vita, as the system decrypts them; on the PS3, from the game's `USRDIR`; on the PS4 and the PS5, from the plugin's copies), applies the mods you choose, and installs the result where rePatch (or r3patch, or the plugin) loads it from. Next to it, `ux0:rePatch/<title ID>/mods.json` lists the mods installed (the same list is put inside the archive too, as `mods.json`, for a mod that shows the list in the game). Nothing of the game's own install is changed. Every install starts again from the game's archives, so turning a mod off and installing again removes it.

The patched game reads up to four patch archives, `patch_data001.psarc` to `patch_data004.psarc`, each over the ones before. So for a patched game, SoundShaper writes an archive of its own with only the files the mods change, always as `patch_data002.psarc`, which no release of the game has (`ux0:rePatch/<title ID>/game_data/patch_data002.psarc` on the Vita, `/dev_hdd0/rePatch/<title ID>/patch_data002.psarc` on the PS3, `/data/soundshaper/psarcs/<title ID>/patch_data002.psarc` on the PS4 and the PS5), a few hundred KB, and leaves the game's archives alone. Next to it goes `patch_data003.psarc`, with the SOUND SHAPER screen for when the game starts. The game shows it itself, after its own first screens and just before the menu, for 3 seconds or until **X** is pressed: the archive also has the game's `Main.gm`, as your mods left it, with that added. If a mod changed `Main.gm` so much that it can't be added, only this screen is missing. It is no mod, so it isn't counted as one, and it is deleted when no mods are installed. A `patch_data003.psarc` that something else put there is left alone, and there is no start screen then. A `patch_data002.psarc` that something else put there is replaced, and the app says so. For a game without its patch, it writes the game's own archive whole, with the mods in it (not on the PS4 and the PS5, whose game has to be 1.14).

It works with every release of the game:

| PS Vita | PS3 | PS4 and PS5 |
| --- | --- | --- |
| PCSA00003 (USA) | NPUA80543 (USA) | CUSA00090 (USA) |
| PCSF00076 (Europe) | NPEA00289 (Europe) | CUSA00040 (Europe) |
| PCSD00027 (Asia) | NPHA80210 (Hong Kong) | CUSA00175 (Asia) |
| PCSC00024 (Japan) | NPJA00081 (Japan) | CUSA00154 (Japan) |

You can mod each and every game version differently!

Some example mods are already present in [mods](/mods/), go check them out!

## Using it

The categories are at the left, with how many mods each has: all of them, the ones turned on, then the server's fixed list (quality of life, online, cheats, custom content, unused content, graphics, debug, other, libraries). A mod whose `category` is none of those is under Other. In the middle are the chosen category's mods, from your mods folder (`ux0:data/soundshaper/` on the Vita) with a switch each, then from the server with a cloud; at the right, the selected mod's screenshot, author, version, description, and where it stands ("In the game", "Turned on, not installed yet"...). The mods installed for the selected version of the game start turned on (as stated by its own `ux0:rePatch/TITLEID/mods.json`).

| Button                 |                                                                                          |
| ---------------------- | ---------------------------------------------------------------------------------------- |
| **D-pad / left stick** | Up and down move through the list; hold to keep going.                                   |
| **L** / **R** (L1 / R1 on the PS3, PS4 and PS5), or left / right | The previous or next category that has mods. |
| **Triangle**           | The selected mod's details: all of its description, its changelog, and its screenshots (**L** / **R**, or **L1** / **R1**, to go through them). |
| **X**                  | Turn a mod on or off (not one that can't be installed, such as one whose `mod.json` is missing or incomplete: it has a red "!", and its card says why). On a mod from the server, download it (see below). |
| **Square**             | Update a mod the server has a newer version of (or download it again, when yours can't be installed). |
| **SELECT** (the touch pad on the PS4 and PS5) | A menu: reload the mods folder and the server's mods, or change which version of the game to mod, when more than one is installed. |
| **START** (OPTIONS on the PS4 and PS5) | Install the mods. Shown, with how many changes there are, only when what is turned on differs from what is installed. |

When an installed mod's folder has a higher `version` in its `mod.json` than the one installed, the list says "Update" next to it, the app says so when it opens, and START is shown so it can be installed.

A mod that can't be applied (see below) is not installed: it stays chosen, so START stays available once it's fixed.

### Mods from the server

After your mods, each category also shows the mods on [sound.ture.fish](https://sound.ture.fish) for your console (`psvita`, `ps3`, or `ps4`, which is the PS5's too) that your mods folder doesn't have, by name, with a cloud (the console has to be online; when it isn't, the app says so and lists only your mods). **X** downloads one, with the mods it needs that your mods folder doesn't have, and **Triangle** shows its details: its description, its changelog, who uploaded it, and its screenshots. When the server has a newer version of one of your mods, the list says "Update" next to it, and **Square** gets it.

The server is set in `config.json` in the mods folder (`ux0:data/soundshaper/config.json`, `/dev_hdd0/soundshaper/config.json`, `/data/soundshaper/mods/config.json`), which the app makes on its first launch with the official one:

```json
{
    "server": "https://sound.ture.fish"
}
```

Put another server's address there to use it instead (a bare host is taken as HTTPS). When the file can't be read or has no `server`, the app uses sound.ture.fish and leaves the file as it is.

A downloaded mod goes into `ux0:data/soundshaper/`, in the folder of the mod that has its `id` already (which it replaces), or else in a folder named after its `id`. Each download is checked against the size and SHA-256 the server gives it, and replaces the old folder only once it is unpacked whole. The mod is then chosen in your list, with what it needs, so START installs it.

The older consoles don't know the certificates servers use now, so the app uses HTTPS without checking the server's certificate, and plain HTTP if HTTPS doesn't work at all (on the PS3, its own TLS is too old for most servers, unless [vitals](https://github.com/nyirsh/vitals) is installed).

## Mods

Each mod is a folder in `ux0:data/soundshaper/`. Mods are applied in the order of their folder names (except that a mod comes after the mods it lists in `dependencies`), so if the order matters, use prefixes like `10-…`, `20-…` to set it. Inside a mod, every file is at the path it has in the game:

```
ux0:data/soundshaper/
  news-image-fix/
    mod.json                                                 what the mod is (required)
    Platformer/MainMenu5/CommunityScreenSidePanel.gm.edit    changes part of that script
  my-banner/
    Platformer/images/bannerHome.png                         replaces that file, or adds it if the game has none
```

- **`mod.json`** is says what the mod is, and every mod must have one (see below).
- **A plain file** replaces the game's file at that path, or is added if the game doesn't have it.
- **A file ending in `.edit`** changes part of the game's file at that path (the path without `.edit`).

### `mod.json`

```json
{
  "name": "Developer tools",
  "id": "dev-tools",
  "version": 1,
  "author": "nyirsh",
  "description": "Adds the developers' log console and colour editor to the debug menu.",
  "category": "debug",
  "platforms": ["psvita"],
  "entities": [],
  "dependencies": ["debug-menu-plus"]
}
```

| Field          | Required | What it is                                                                                                                                                                                  |
| -------------- | -------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `name`         | yes      | Text, not empty. Shown in the app and in the game.                                                                                                                                          |
| `id`           | yes      | Text, not empty, at most 63 bytes. It has to be unique: if two mods have the same id, neither of them can be chosen. Other mods refer to it in `dependencies`, and the installed list uses it. Keep it the same between versions. |
| `version`      | yes      | A number.                                                                                                                                                                                   |
| `author`       | yes      | Text.                                                                                                                                                                                       |
| `description`  | yes      | Text.                                                                                                                                                                                       |
| `category`     | yes      | Text, not empty: `qol`, `cheat`, `custom_content`, `unused_content`, `debug`, `graphics`, `online`, `library` or `other`. Shown in the app and in the game.                                                     |
| `platforms`    | yes      | A list of at least one platform the mod works on: `ps3`, `psvita`, `ps4`, `rpcs3` or `openegg`. The Vita's app installs for `psvita`, the PS3's for `ps3`, and the PS4's and the PS5's for `ps4` (the PS5 plays the PS4's game), so a mod without its console's is listed in red and can't be chosen. |
| `entities`     | yes      | A list of the ids of the custom entities the mod adds (at most 32, each at most 63 bytes). Use `[]` if it adds none.                                                                        |
| `dependencies` | no       | A list of the `id`s of mods this one needs (at most 16). Choosing the mod also chooses them, and un-choosing one of them also un-chooses this mod; the app says when it does, and marks a chosen mod another one needs with "needed by …". They are applied before it. A mod whose dependencies are missing or can't be installed, or that needs itself through them, is listed in red and can't be chosen; if one of them fails while installing, this mod is skipped too. |
| `changelog`    | no       | Text: what this version changes (at most 4000 characters, as the server allows). Shown in the mod's details, under its description. |
| `screenshots`  | no       | A list of up to 6 paths, from the mod's folder, of PNG, JPEG or WebP images (at most 2 MB each, for the server). They are not game files, so they are not installed. The app shows PNG and JPEG ones in the mod's details. Paths that leave the mod's folder make the mod invalid. |
| `exclude`      | no       | A list of up to 32 paths, from the mod's folder, of files or folders that are not game files, so they are not installed (a folder leaves out everything in it). For tests, sources, notes and the like (`"exclude": ["tests"]`). `mod.json`, a top-level README, and the screenshots are never installed anyway. Paths that leave the mod's folder make the mod invalid. It is not in the `mods.json` the game gets. |
| `repositoryUrl` | no      | Where the mod's source is, such as its Git repository: an `http` or `https` URL of at most 511 bytes, as the server takes it. Shown in the mod's details, and in the `mods.json` the game gets. |

A mod without a `mod.json`, or with one that is not valid JSON, leaves out a required field, or has a field that is wrong, is still listed, but in red with what is wrong, and can't be chosen.

When mods are installed, the archive gets a `mods.json` with the ones that were applied, in the order they were applied, for the game to read. `generated_by` says which SoundShaper made it, and its version, and `platform` the platform it installed for (`psvita`, `ps3` or `ps4`; another installer says its own, such as `rpcs3` or `openegg`, which the game can't tell from a PS3 itself):

```json
{
  "generated_by": "SoundShaper 1.30",
  "platform": "psvita",
  "mods": [
    { "name": "Debug menu plus", "id": "debug-menu-plus", "version": 1, "author": "nyirsh", "description": "...", "category": "debug", "platforms": ["psvita"], "entities": [], "dependencies": [] },
    { "name": "Developer tools", "id": "dev-tools", "version": 1, "author": "nyirsh", "description": "...", "category": "debug", "platforms": ["psvita"], "entities": [], "dependencies": ["debug-menu-plus"] }
  ]
}
```

A file that only the base game has can be edited or replaced too. The result goes into the patch archive (if it exists), which the game reads first.

A mod is applied whole or not at all. When one of its edits can't be made, or it has no game files, none of its files are used, and the app says why. The other mods still apply.

### `.edit` files

An edit file is a series of blocks:

```
# Comments, outside blocks, start with #

@@ find
text to find
@@ replace
what it becomes
@@ end

@@ after
text to find
@@ insert
lines to add after the line the text ends on
@@ end

@@ before
text to find
@@ insert
lines to add before the line the text starts on
@@ end
```

- A block's text is its lines exactly as written, without the last line break. It can be part of a line, or many lines. A replacement can be longer, shorter, or empty, to delete the text.
- Empty lines, and lines of only spaces and tabs, at the start and end of a block are left out, so blocks can be spaced out from the `@@` lines for readability. Blank lines in the middle of a block are part of it.
- The text to find must be in the file **exactly once**. Text that isn't there, or is there more than once, fails the mod rather than changing the wrong place.
- `@@ find any-indent` (and `@@ after any-indent`, `@@ before any-indent`) ignores spaces and tabs at the start of lines when finding the text, so the edit still applies when indentation differs. The text to find then starts at the start of a line. Indentation is also taken care of in what is written: write the replacement or the lines to insert as they would look next to the text to find, as you wrote it, and they are moved to where that text is in the file. So an `any-indent` edit can be written flush left:

  ```
  @@ after any-indent
  pushBackTable=function(vals) {
      if (!?vals) {
  @@ insert
          // inside the if, whatever its indentation in the file
  @@ end
  ```

  Without `any-indent`, everything is matched and written exactly as it is.

- Line breaks don't matter: the game's scripts use Windows line breaks, and an edit file written with either kind works.
- Edits are made in order, each on the file as the ones before it left it, after any earlier mod's changes.

## Building

The code the consoles share is in `shared/`: the app itself (`shared/app/app.c`, its screens and what they do) and the mod logic (`shared/src/`: archives, edits, mods, the server's API). Each console's folder has only what is under it, behind `shared/app/platform.h`, `text.h` and `http.h`: `psv/` the Vita's (vita2d, its font, SceHttp, mounting the game), `ps3/` the PS3's (the screen drawn in software onto the RSX, cellFont, libhttp), `ps4/` the PS4's (the screen drawn in software, stb_truetype with a font of its own, SceHttp), `ps5/` the PS5's (the PS4's drawing and text, on a PS5 app's screen, memory and pad). All have one version, [VERSION](VERSION).

```
make            # all: psv/build/soundshaper.vpk, ps3/build/soundshaper.pkg, ps4/build/soundshaper-ps4.pkg and ps5/build/soundshaper-ps5.zip
make psv        # the Vita's, with VitaSDK installed ($VITASDK)
make ps3        # the PS3's, in the vitals-ps3-sdk Docker image (nyirsh/vitals-ps3-sdk)
make ps4        # the PS4's, in the vitals-ps4-sdk Docker image (nyirsh/vitals-ps4-sdk)
make ps5        # the PS5's, in the vitals-ps5-sdk Docker image (nyirsh/vitals-ps5-sdk)
make preview    # the PS4's app on this machine, saving its screens as pictures (tests/preview_main.c), after make ps4
make clean
```

The PS3's, the PS4's and the PS5's builds download what their SDKs don't have, pinned and checked against their SHA-256 (`ps3/dependencies.cmake`): zlib, and stb_image for the screenshots.

The PS5's SDK makes payloads, so what turns the build into a PS5 app is in `ps5/tooling/`, from [ps5-native-app-boilerplate](https://github.com/drakmor/ps5-native-app-boilerplate). It is under the GPL, version 3 or later, and so the PS5's app is too ([ps5/LICENSE](ps5/LICENSE)). `tests/ps5_test.sh <root> <results>` runs the finished PS5 app on a computer, in Docker, against a pretend console with a copy of `/data/soundshaper`: its screens and what it installs must be the same as `make preview`'s.

### CI and releases

Every push runs `.gitlab-ci.yml` on a self-hosted GitLab runner, as r3patch's does ([docs/self-hosted-runner.md](docs/self-hosted-runner.md) sets it up): every app built in their SDKs' images, and `make test` (the host tests). On a push to `main`, once those passed, the version in [VERSION](VERSION) is released if it isn't yet: a tag, a release with its [CHANGELOG.md](CHANGELOG.md) section as the notes, and `soundshaper.vpk`, `soundshaper.pkg`, `soundshaper-ps4.pkg` and `soundshaper-ps5.zip` attached (`tools/release.py`), on GitLab and on the GitHub mirror, [nyirsh/soundshaper](https://github.com/nyirsh/soundshaper). To release, raise `VERSION`, add its section to `CHANGELOG.md`, and push both to `main`.

### On the consoles

As with [vitals](https://github.com/nyirsh/vitals), the consoles are reached over FTP: the Vita through VitaShell's server (SELECT in VitaShell starts it), the PS3 through webMAN MOD's, the PS4 through GoldHEN's, the PS5 through any FTP server on it. Put their addresses in `.env` (`cp .env.example .env`), then name the console and a command (without a console, it runs on all of them):

```
make psv upload-app   # builds the app and puts it on the console: ux0:data/soundshaper/ for VitaShell, /dev_hdd0/packages/ for the Package Manager, /data/pkg/ for GoldHEN's Package Installer, /data/homebrew/ for ShadowMountPlus
make ps3 mods         # this repository's mods for that console into its mods folder, each replacing its folder (MODS="toast mods-list" for only those)
make ps3 status       # config.json, the mods folder, and what is installed for each copy of the game
make ps3 fetch        # config.json and each copy's mods.json into fetched/ps3/
make ps3 screenshot   # the running app's screen into fetched/ps3/ (on the Vita: the newest PS + START screenshot; not on the PS4 and PS5)
make ps3 reboot       # the PS3 only, through webMAN MOD's web server
```

The PS3's screenshot works through a switch: while a file named `screenshot` is in `/dev_hdd0/soundshaper/`, the app saves its screen there as `screenshot.bmp` every two seconds (in RPCS3 too); `make ps3 screenshot` puts the switch there, brings the picture back, and takes both off again.

`tests/host_main.c` runs the same mod logic on a computer, on archives copied from the game (`make host`, or `make host HOST_PS3=1` or `HOST_PS4=1` to apply mods as that console's app does):

```
build/soundshaper-host game_data.psarc patch_data001.psarc <mods folder> out.psarc [mods.json]
```

With `SOUNDSHAPER_ONLY_CHANGES=1` set, it writes an archive of only the changed files, as the app does for a patched game.