#!/usr/bin/env python3
"""Talks to a PS3 over FTP and HTTP (webMAN MOD's servers), as vitals' tools do:

    ps3/tools/ps3_comms.py app              uploads ps3/build/soundshaper.pkg (make ps3) to /dev_hdd0/packages/, for the XMB's
                                            Package Manager to install
    ps3/tools/ps3_comms.py mods [NAME ...]  puts the repository's mods (those named, else every one made for ps3) in
                                            /dev_hdd0/soundshaper/, each replacing its folder there
    ps3/tools/ps3_comms.py status           SoundShaper's config.json, the mods folder, and what is installed for each copy
    ps3/tools/ps3_comms.py fetch            config.json and each copy's mods.json into fetched/ps3/, left on the console
    ps3/tools/ps3_comms.py screenshot       the app's screen, while it runs, into fetched/ps3/screenshot.bmp (and .png)
    ps3/tools/ps3_comms.py reboot           a reboot through webMAN MOD, waiting until it's back

The console is PS3_HOST, port PS3_PORT (21), and webMAN MOD's web server at PS3_HTTP_PORT (80), from the environment or else from .env
at the top of the repository (copy .env.example)."""

import argparse
import ftplib
import os
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "..", "shared", "tools"))
import console_ftp  # noqa: E402

MODS_ROOT = "/dev_hdd0/soundshaper"
REPATCH = "/dev_hdd0/rePatch"
PACKAGES = "/dev_hdd0/packages"
# ps3/src/platform_ps3.c's: while the switch is there, the app saves its screen as the BMP every two seconds
SCREENSHOT_SWITCH = MODS_ROOT + "/screenshot"
SCREENSHOT = MODS_ROOT + "/screenshot.bmp"
# ps3/src/platform_ps3.c's
TITLES = ["NPUA80543", "NPEA00289", "NPJA00081", "NPHA80210"]
PKG = os.path.join(ROOT, "build", "soundshaper.pkg")
FETCHED = console_ftp.fetched_folder("ps3")


def host():
    return console_ftp.host("PS3_HOST", "the console")


def connect():
    return console_ftp.connect(host(), int(os.environ.get("PS3_PORT", "21")), "is webMAN MOD's FTP server on?")


def reboot():
    """A reboot through webMAN MOD, then waits until its FTP server answers again"""
    url = f"http://{host()}:{os.environ.get('PS3_HTTP_PORT', '80')}/restart.ps3"
    try:
        urllib.request.urlopen(url, timeout=15).read()
    except (urllib.error.URLError, OSError):
        pass  # webMAN may drop the connection as the console goes down
    print(f"{url}: rebooting")
    # First until FTP stops answering (the console is going down), then until it answers again
    for going_down, limit in ((True, 60), (False, 240)):
        deadline = time.monotonic() + limit
        while time.monotonic() < deadline:
            try:
                connect().quit()
                answering = True
            except (ftplib.all_errors, SystemExit):
                answering = False
            if answering != going_down:
                break
            time.sleep(2 if going_down else 5)
        else:
            sys.exit("The console didn't go down within a minute: is webMAN MOD's web server on?"
                     if going_down else "The console didn't answer within 4 minutes: check it")
    print("The console is back.")


def screenshot(ftp):
    """The switch put in the mods folder, the app's next BMP waited for and brought back, then both taken off the console"""
    console_ftp.make_directory(ftp, MODS_ROOT)
    console_ftp.delete(ftp, SCREENSHOT)
    console_ftp.write(ftp, SCREENSHOT_SWITCH, b"")
    try:
        data, deadline = None, time.monotonic() + 15
        while time.monotonic() < deadline:
            time.sleep(3)
            data = console_ftp.read(ftp, SCREENSHOT)
            # Whole once its size is the header's
            if data and len(data) >= 54 and len(data) == int.from_bytes(data[2:6], "little"):
                break
            data = None
        if data is None:
            sys.exit("No screenshot within 15 seconds: is SoundShaper running?")
    finally:
        console_ftp.delete(ftp, SCREENSHOT_SWITCH)
    console_ftp.delete(ftp, SCREENSHOT)
    os.makedirs(FETCHED, exist_ok=True)
    local = os.path.join(FETCHED, "screenshot.bmp")
    with open(local, "wb") as file:
        file.write(data)
    print(f"{SCREENSHOT} -> {os.path.relpath(local, console_ftp.REPOSITORY)}")
    # A PNG beside it, where macOS's sips is there to make it
    if shutil.which("sips"):
        png = local[:-4] + ".png"
        subprocess.run(["sips", "-s", "format", "png", local, "--out", png], check=False, capture_output=True)
        print(f"-> {os.path.relpath(png, console_ftp.REPOSITORY)}")


def main():
    console_ftp.load_env()
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("app", "mods", "status", "fetch", "screenshot", "reboot"))
    parser.add_argument("names", nargs="*", help="for mods: the mods/ folders to upload (every ps3 one when none)")
    arguments = parser.parse_args()
    if arguments.command == "reboot":
        reboot()
        return
    ftp = connect()
    try:
        if arguments.command == "app":
            console_ftp.upload_app(ftp, PKG, f"{PACKAGES}/soundshaper-{console_ftp.release()}.pkg",
                                   "Install it from the XMB: Game, Package Manager, Install Package Files, Standard.")
        elif arguments.command == "mods":
            console_ftp.upload_mods(ftp, MODS_ROOT, "ps3", arguments.names)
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
