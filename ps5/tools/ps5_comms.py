#!/usr/bin/env python3
"""Talks to a PS5 with an FTP server, as the other consoles' tools do:

    ps5/tools/ps5_comms.py app              uploads ps5/build/PPSA77428 (make ps5) to /data/homebrew/, for ShadowMountPlus to put on
                                            the home screen
    ps5/tools/ps5_comms.py mods [NAME ...]  puts the repository's mods (those named, else every one made for ps4) in
                                            /data/soundshaper/mods/, each replacing its folder there
    ps5/tools/ps5_comms.py status           SoundShaper's config.json, the mods folder, and what is installed for each copy
    ps5/tools/ps5_comms.py fetch            config.json and each copy's mods.json into fetched/ps5/, left on the console

The console is PS5_HOST, port PS5_PORT (2121), from the environment or else from .env at the top of the repository (copy
.env.example)."""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "..", "shared", "tools"))
import console_ftp  # noqa: E402

# ps5/src/platform_ps5.c's
MODS_ROOT = "/data/soundshaper/mods"
PSARCS = "/data/soundshaper/psarcs"
TITLES = ["CUSA00090", "CUSA00040", "CUSA00154", "CUSA00175"]
TITLE = "PPSA77428"
APP = os.path.join(ROOT, "build", TITLE)
HOMEBREW = "/data/homebrew"


def upload_app(ftp):
    """The app's folder, in place of the one there. What makes ShadowMountPlus see an app, param.json, goes last"""
    if not os.path.isfile(os.path.join(ROOT, "build", "soundshaper-ps5.zip")):
        sys.exit("ps5/build/soundshaper-ps5.zip is missing: make ps5 first")
    target = f"{HOMEBREW}/{TITLE}"
    files = sorted((os.path.relpath(os.path.join(folder, name), APP) for folder, _, names in os.walk(APP) for name in names),
                   key=lambda path: (path.endswith("param.json"), path == "eboot.bin", path))
    for path in files:
        remote = f"{target}/{path}"
        console_ftp.make_directory(ftp, console_ftp.split(remote)[0])
        console_ftp.upload_file(ftp, os.path.join(APP, path), remote)
        print(f"{path} -> {remote}")
    print("Close SoundShaper first if it was open. With ShadowMountPlus running, it is on the home screen in a minute.")


def main():
    console_ftp.load_env()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("app", "mods", "status", "fetch"))
    parser.add_argument("names", nargs="*", help="for mods: the mods/ folders to upload (every ps4 one when none)")
    arguments = parser.parse_args()
    ftp = console_ftp.connect(console_ftp.host("PS5_HOST", "the PS5"), int(os.environ.get("PS5_PORT", "2121")),
                              "is its FTP server on?")
    try:
        if arguments.command == "app":
            upload_app(ftp)
        elif arguments.command == "mods":
            console_ftp.upload_mods(ftp, MODS_ROOT, "ps4", arguments.names)
        elif arguments.command == "status":
            console_ftp.status(ftp, MODS_ROOT, PSARCS, TITLES)
        else:
            console_ftp.fetch(ftp, MODS_ROOT, PSARCS, TITLES, console_ftp.fetched_folder("ps5"))
    finally:
        ftp.quit()


if __name__ == "__main__":
    main()
