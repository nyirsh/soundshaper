#!/usr/bin/env python3
"""Talks to a PS4 over FTP (GoldHEN's server), as the other consoles' tools do:

    ps4/tools/ps4_comms.py app              uploads ps4/build/soundshaper-ps4.pkg (make ps4) to /data/pkg/, for GoldHEN's Package
                                            Installer to install
    ps4/tools/ps4_comms.py mods [NAME ...]  puts the repository's mods (those named, else every one made for ps4) in
                                            /data/soundshaper/mods/, each replacing its folder there
    ps4/tools/ps4_comms.py status           SoundShaper's config.json, the mods folder, and what is installed for each copy
    ps4/tools/ps4_comms.py fetch            config.json and each copy's mods.json into fetched/ps4/, left on the console

The console is PS4_HOST, port PS4_PORT (2121), from the environment or else from .env at the top of the repository (copy
.env.example)."""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "..", "shared", "tools"))
import console_ftp  # noqa: E402

# ps4/src/platform_ps4.c's
MODS_ROOT = "/data/soundshaper/mods"
PSARCS = "/data/soundshaper/psarcs"
TITLES = ["CUSA00090", "CUSA00040", "CUSA00154", "CUSA00175"]
PACKAGES = "/data/pkg"
PKG = os.path.join(ROOT, "build", "soundshaper-ps4.pkg")


def main():
    console_ftp.load_env()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("app", "mods", "status", "fetch"))
    parser.add_argument("names", nargs="*", help="for mods: the mods/ folders to upload (every ps4 one when none)")
    arguments = parser.parse_args()
    ftp = console_ftp.connect(console_ftp.host("PS4_HOST", "the console"), int(os.environ.get("PS4_PORT", "2121")),
                              "is GoldHEN's FTP server on?")
    try:
        if arguments.command == "app":
            console_ftp.upload_app(ftp, PKG, f"{PACKAGES}/soundshaper-{console_ftp.release()}.pkg",
                                   "Install it from Settings, Debug Settings, Game, Package Installer.")
        elif arguments.command == "mods":
            console_ftp.upload_mods(ftp, MODS_ROOT, "ps4", arguments.names)
        elif arguments.command == "status":
            console_ftp.status(ftp, MODS_ROOT, PSARCS, TITLES)
        else:
            console_ftp.fetch(ftp, MODS_ROOT, PSARCS, TITLES, console_ftp.fetched_folder("ps4"))
    finally:
        ftp.quit()


if __name__ == "__main__":
    main()
