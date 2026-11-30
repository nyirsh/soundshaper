# SoundShaper

Mods for Sound Shapes on the PS Vita and the PS3, installed with [rePatch](https://github.com/dots-tb/rePatch-reDux0) on the Vita and [r3patch](https://gitlab.com/nyirsh/r3patch) on the PS3.

| Console | Package | Mods folder | Installed into | Needs |
| --- | --- | --- | --- | --- |
| PS Vita | `soundshaper.vpk` | `ux0:data/soundshaper/` | `ux0:rePatch/<title ID>/` | HENkaku with unsafe homebrew enabled, rePatch |
| PS3 | `soundshaper.pkg` | `/dev_hdd0/soundshaper/` | `/dev_hdd0/rePatch/<title ID>/` | CFW (or PS3HEN), r3patch |

Both apps are the same app, with the same screens and buttons; below, the Vita's paths stand for both (see the table for the PS3's).

<img src="screenshots/choose_mods.png" alt="Screenshot of SoundShaper" width="500"/>

SoundShaper reads the game's own archives (on the Vita, as the system decrypts them; on the PS3, from the game's `USRDIR`), applies the mods you choose, and installs the result where rePatch (or r3patch) loads it from. Next to it, `ux0:rePatch/<title ID>/mods.json` lists the mods installed (the same list is put inside the archive too, as `mods.json`, for a mod that shows the list in the game). Nothing of the game's own install is changed. Every install starts again from the game's archives, so turning a mod off and installing again removes it.

The patched game reads up to four patch archives, `patch_data001.psarc` to `patch_data004.psarc`, each over the ones before. So for a patched game, SoundShaper writes an archive of its own with only the files the mods change, as the next number the game does not use (normally `ux0:rePatch/<title ID>/game_data/patch_data002.psarc` on the Vita, `/dev_hdd0/rePatch/<title ID>/patch_data002.psarc` on the PS3), a few hundred KB, and leaves the game's archives alone. For a game without its patch, it writes the game's own archive whole, with the mods in it.

It works with every release of the game:

| PS Vita | PS3 |
| --- | --- |
| PCSA00003 (USA) | NPUA80543 (USA) |
| PCSF00076 (Europe) | NPEA00289 (Europe) |
| PCSD00027 (Asia) | NPHA80210 (Hong Kong) |
| PCSC00024 (Japan) | NPJA00081 (Japan) |

You can mod each and every game version differently!

Some example mods are already present in [mods](/mods/), go check them out!

## Using it

The list shows every mod in `ux0:data/soundshaper/`, and under it the selected mod's author, version and description, with the already installed ones for the selected version game pre-chosen (as stated by its own `ux0:rePatch/TITLEID/mods.json`).

| Button                 |                                                                                          |
| ---------------------- | ---------------------------------------------------------------------------------------- |
| **D-pad / left stick** | Moves through the list.                                                                  |
| **Triangle**           | The selected mod's details: all of its description, its changelog, and its screenshots (**L** / **R**, or **L1** / **R1**, to go through them). |
| **X**                  | Toggle a mod (not one whose `mod.json` is missing or incomplete: it is shown in red). On a mod from the server, download it (see below). |
| **R** (R1 on the PS3)  | Update a mod the server has a newer version of (or download it again, when yours can't be installed). |
| **Square**             | Change game version to mod, only shown when more than one copy of the game is installed. |
| **SELECT**             | Reload the mods folder, and the server's mods.                                           |
| **START**              | Install the mods. Shown only when what is chosen differs from what is installed.         |

When an installed mod's folder has a higher `version` in its `mod.json` than the one installed, the list says "update: version 1 to 2" next to it, the app says so when it opens, and START is shown so it can be installed.

A mod that can't be applied (see below) is not installed: it stays chosen, so START stays available once it's fixed.

### Mods from the server

Under your mods, the list also shows the mods on [sound.ture.fish](https://sound.ture.fish) for your console (`psvita` or `ps3`) that your mods folder doesn't have, by name, with their version and size (the console has to be online; when it isn't, the app says so and lists only your mods). **X** downloads one, with the mods it needs that your mods folder doesn't have, and **Triangle** shows its details: its description, its changelog, who uploaded it, and its screenshots. When the server has a newer version of one of your mods, the list says "version 2 on the server" next to it, and **R** gets it.

The server is set in `config.json` in the mods folder (`ux0:data/soundshaper/config.json`, `/dev_hdd0/soundshaper/config.json`), which the app makes on its first launch with the official one:

```json
{
    "server": "https://sound.ture.fish"
}
```

Put another server's address there to use it instead (a bare host is taken as HTTPS). When the file can't be read or has no `server`, the app uses sound.ture.fish and leaves the file as it is.

A downloaded mod goes into `ux0:data/soundshaper/`, in the folder of the mod that has its `id` already (which it replaces), or else in a folder named after its `id`. Each download is checked against the size and SHA-256 the server gives it, and replaces the old folder only once it is unpacked whole. The mod is then chosen in your list, with what it needs, so START installs it.

Neither console knows the certificates servers use now, so the app uses HTTPS without checking the server's certificate, and plain HTTP if HTTPS doesn't work at all (on the PS3, its own TLS is too old for most servers, unless [vitals](https://github.com/nyirsh/vitals) is installed).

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
| `platforms`    | yes      | A list of at least one platform the mod works on: `ps3`, `psvita`, `ps4`, `rpcs3` or `openegg`. The Vita's app installs for `psvita` and the PS3's for `ps3`, so a mod without its console's is listed in red and can't be chosen. |
| `entities`     | yes      | A list of the ids of the custom entities the mod adds (at most 32, each at most 63 bytes). Use `[]` if it adds none.                                                                        |
| `dependencies` | no       | A list of the `id`s of mods this one needs (at most 16). Choosing the mod also chooses them, and un-choosing one of them also un-chooses this mod; the app says when it does, and marks a chosen mod another one needs with "needed by …". They are applied before it. A mod whose dependencies are missing or can't be installed, or that needs itself through them, is listed in red and can't be chosen; if one of them fails while installing, this mod is skipped too. |
| `changelog`    | no       | Text: what this version changes (at most 4000 characters, as the server allows). Shown in the mod's details, under its description. |
| `screenshots`  | no       | A list of up to 6 paths, from the mod's folder, of PNG, JPEG or WebP images (at most 2 MB each, for the server). They are not game files, so they are not installed. The app shows PNG and JPEG ones in the mod's details. Paths that leave the mod's folder make the mod invalid. |
| `exclude`      | no       | A list of up to 32 paths, from the mod's folder, of files or folders that are not game files, so they are not installed (a folder leaves out everything in it). For tests, sources, notes and the like (`"exclude": ["tests"]`). `mod.json`, a top-level README, and the screenshots are never installed anyway. Paths that leave the mod's folder make the mod invalid. It is not in the `mods.json` the game gets. |
| `repositoryUrl` | no      | Where the mod's source is, such as its Git repository: an `http` or `https` URL of at most 511 bytes, as the server takes it. Shown in the mod's details, and in the `mods.json` the game gets. |

A mod without a `mod.json`, or with one that is not valid JSON, leaves out a required field, or has a field that is wrong, is still listed, but in red with what is wrong, and can't be chosen.

When mods are installed, the archive gets a `mods.json` with the ones that were applied, in the order they were applied, for the game to read. `generated_by` says which SoundShaper made it, and its version, and `platform` the platform it installed for (`psvita` or `ps3`; another installer says its own, such as `rpcs3` or `openegg`, which the game can't tell from a PS3 itself):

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

The code both consoles share is in `shared/`: the app itself (`shared/app/app.c`, its screens and what they do) and the mod logic (`shared/src/`: archives, edits, mods, the server's API). Each console's folder has only what is under it, behind `shared/app/platform.h`, `text.h` and `http.h`: `psv/` the Vita's (vita2d, its font, SceHttp, mounting the game), `ps3/` the PS3's (the screen drawn in software onto the RSX, cellFont, libhttp). Both have one version, [VERSION](VERSION).

```
make            # both: psv/build/soundshaper.vpk and ps3/build/soundshaper.pkg
make psv        # the Vita's, with VitaSDK installed ($VITASDK)
make ps3        # the PS3's, in the vitals-ps3-sdk Docker image (nyirsh/vitals-ps3-sdk)
make clean
```

The PS3's build downloads what its SDK doesn't have, pinned and checked against their SHA-256 (`ps3/dependencies.cmake`): zlib, and stb_image for the screenshots.

### CI and releases

Every push runs `.gitlab-ci.yml` on a self-hosted GitLab runner, as r3patch's does ([docs/self-hosted-runner.md](docs/self-hosted-runner.md) sets it up): both apps built in their SDKs' images, and `make test` (the host tests). On a push to `main`, once those passed, the version in [VERSION](VERSION) is released if it isn't yet: a tag, a release with its [CHANGELOG.md](CHANGELOG.md) section as the notes, and `soundshaper.vpk` and `soundshaper.pkg` attached (`tools/release.py`), on GitLab and on the GitHub mirror, [nyirsh/soundshaper](https://github.com/nyirsh/soundshaper). To release, raise `VERSION`, add its section to `CHANGELOG.md`, and push both to `main`.

### On the consoles

As with [vitals](https://github.com/nyirsh/vitals), the consoles are reached over FTP: the Vita through VitaShell's server (SELECT in VitaShell starts it), the PS3 through webMAN MOD's. Put their addresses in `.env` (`cp .env.example .env`), then name the console and a command (without a console, it runs on both):

```
make psv upload-app   # builds the app and puts it on the console: ux0:data/soundshaper/ for VitaShell, /dev_hdd0/packages/ for the Package Manager
make ps3 mods         # this repository's mods for that console into its mods folder, each replacing its folder (MODS="toast mods-list" for only those)
make ps3 status       # config.json, the mods folder, and what is installed for each copy of the game
make ps3 fetch        # config.json and each copy's mods.json into fetched/ps3/
make ps3 screenshot   # the running app's screen into fetched/ps3/ (on the Vita: the newest PS + START screenshot)
make ps3 reboot       # the PS3 only, through webMAN MOD's web server
```

The PS3's screenshot works through a switch: while a file named `screenshot` is in `/dev_hdd0/soundshaper/`, the app saves its screen there as `screenshot.bmp` every two seconds (in RPCS3 too); `make ps3 screenshot` puts the switch there, brings the picture back, and takes both off again.

`tests/host_main.c` runs the same mod logic on a computer, on archives copied from the game (`make host`, or `make host HOST_PS3=1` to apply mods as the PS3's app does):

```
build/soundshaper-host game_data.psarc patch_data001.psarc <mods folder> out.psarc [mods.json]
```

With `SOUNDSHAPER_ONLY_CHANGES=1` set, it writes an archive of only the changed files, as the app does for a patched game.