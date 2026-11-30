#!/usr/bin/env python3
"""Talks to a Vita over FTP (VitaShell's server, started with SELECT in VitaShell), as vitals' tools do:

    psv/tools/vita_comms.py app              uploads psv/build/soundshaper.vpk (make psv) to
                                             ux0:data/soundshaper/soundshaper-<VERSION>.vpk, for VitaShell to install
    psv/tools/vita_comms.py mods [NAME ...]  puts the repository's mods (those named, else every one made for psvita) in
                                             ux0:data/soundshaper/, each replacing its folder there
    psv/tools/vita_comms.py status           SoundShaper's config.json, the mods folder, and what is installed for each copy
    psv/tools/vita_comms.py fetch            config.json and each copy's mods.json into fetched/psv/, left on the Vita
    psv/tools/vita_comms.py screenshot       the newest screenshot in ux0:picture/SCREENSHOT (PS + START takes one) into fetched/psv/

The Vita is VITA_HOST, port VITA_PORT (1337, VitaShell's), from the environment or else from .env at the top of the repository (copy
.env.example). The mods folder lists only folders, so the VPK beside the mods is left out of it."""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "..", "shared", "tools"))
import console_ftp  # noqa: E402

# VitaShell's FTP paths: each device is a folder at the top, named with its colon
MODS_ROOT = "/ux0:/data/soundshaper"
REPATCH = "/ux0:/rePatch"
SCREENSHOTS = "/ux0:/picture/SCREENSHOT"
# psv/src/platform_vita.c's
TITLES = ["PCSA00003", "PCSF00076", "PCSD00027", "PCSC00024"]
VPK = os.path.join(ROOT, "build", "soundshaper.vpk")
FETCHED = console_ftp.fetched_folder("psv")


def connect():
    host = console_ftp.host("VITA_HOST", "the Vita")
    return console_ftp.connect(host, int(os.environ.get("VITA_PORT", "1337")),
                               "is VitaShell's FTP server on? SELECT in VitaShell starts it")


def screenshot(ftp):
    """The newest screenshot: the system keeps them in a folder per app, named by when they were taken"""
    newest = None
    folders = console_ftp.entries(ftp, SCREENSHOTS) or {}
    for folder, (is_folder, _size) in folders.items():
        if not is_folder:
            continue
        for name, (is_file_folder, _size) in (console_ftp.entries(ftp, f"{SCREENSHOTS}/{folder}") or {}).items():
            if not is_file_folder and (newest is None or name > newest[1]):
                newest = (folder, name)
    if newest is None:
        sys.exit(f"No screenshots in {SCREENSHOTS}: PS + START takes one (when the app allows it)")
    path = f"{SCREENSHOTS}/{newest[0]}/{newest[1]}"
    os.makedirs(FETCHED, exist_ok=True)
    local = os.path.join(FETCHED, newest[1])
    with open(local, "wb") as file:
        file.write(console_ftp.read(ftp, path))
    print(f"{path} -> {os.path.relpath(local, console_ftp.REPOSITORY)}")


def main():
    console_ftp.load_env()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("app", "mods", "status", "fetch", "screenshot"))
    parser.add_argument("names", nargs="*", help="for mods: the mods/ folders to upload (every psvita one when none)")
    arguments = parser.parse_args()
    ftp = connect()
    try:
        if arguments.command == "app":
            console_ftp.upload_app(ftp, VPK, f"{MODS_ROOT}/soundshaper-{console_ftp.release()}.vpk",
                                   f"Install it with VitaShell: ux0:data/soundshaper/soundshaper-{console_ftp.release()}.vpk, "
                                   "Cross, then Install.")
        elif arguments.command == "mods":
            console_ftp.upload_mods(ftp, MODS_ROOT, "psvita", arguments.names)
        elif arguments.command == "status":
            console_ftp.status(ftp, MODS_ROOT, REPATCH, TITLES)
        elif arguments.command == "fetch":
            console_ftp.fetch(ftp, MODS_ROOT, REPATCH, TITLES, FETCHED)
        else:
            screenshot(ftp)
    finally:
        ftp.quit()


if __name__ == "__main__":
    main()
