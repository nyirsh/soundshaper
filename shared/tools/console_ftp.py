"""What every console's tools do the same way (psv/tools/vita_comms.py, ps3/tools/ps3_comms.py, ps4/tools/ps4_comms.py), as vitals has them
(github.com/nyirsh/vitals, shared/tools/console_ftp.py): the settings in .env, connecting, putting the app and the repository's mods on
the console, and copying files off it without touching them."""

import ftplib
import io
import json
import os
import sys

REPOSITORY = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MODS = os.path.join(REPOSITORY, "mods")


def release():
    """The release being built, from VERSION at the top of the repository"""
    with open(os.path.join(REPOSITORY, "VERSION"), encoding="utf-8") as file:
        return file.read().strip()


def fetched_folder(console):
    """Where what's brought back from a console goes: fetched/<console> at the top of the repository, which isn't committed"""
    return os.path.join(REPOSITORY, "fetched", console)


def load_env():
    """.env's KEY=VALUE lines into the environment, where they aren't set already (# comments)"""
    try:
        with open(os.path.join(REPOSITORY, ".env"), encoding="utf-8") as env:
            lines = env.read().splitlines()
    except FileNotFoundError:
        return
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        if key.startswith("export "):
            key = key[len("export "):]
        key = key.strip()
        if not os.environ.get(key):
            os.environ[key] = value.strip().strip("'\"")


def host(variable, console):
    value = os.environ.get(variable, "")
    if not value:
        sys.exit(f"{variable} isn't set: put {console}'s address in .env (cp .env.example .env)")
    return value


def connect(address, port, hint):
    # Replies after a listing can carry bytes that aren't UTF-8 (webMAN MOD's 0xb0, a degree sign)
    ftp = ftplib.FTP(encoding="latin1")
    try:
        ftp.connect(address, port, timeout=30)
    except OSError as error:
        sys.exit(f"{address}: {error} ({hint})")
    ftp.login()
    return ftp


def split(path):
    folder, name = path.rsplit("/", 1)
    return folder or "/", name


def make_directory(ftp, path):
    """path and every folder above it that is missing"""
    parts = [part for part in path.split("/") if part]
    for i in range(1, len(parts) + 1):
        try:
            ftp.mkd("/" + "/".join(parts[:i]))
        except ftplib.error_perm:
            pass  # already there, or one the server won't make (a device's)


def entries(ftp, folder):
    """The entries of folder as {name: (is_folder, size)}; None when it isn't there. Both consoles' servers answer LIST as ls -l does:
    the name is the ninth field, and a folder's line starts with d. Leaves folder the current one"""
    lines = []
    try:
        ftp.cwd(folder)
        ftp.retrlines("LIST", lines.append)
    except ftplib.error_perm:
        return None
    found = {}
    for line in lines:
        fields = line.split(None, 8)
        if len(fields) < 9 or fields[8] in (".", ".."):
            continue
        try:
            size = int(fields[4])
        except ValueError:
            size = None
        found[fields[8]] = (line.startswith("d"), size)
    return found


def read(ftp, path):
    """The file's bytes, or None when it isn't there. Every command works in the file's own folder, with its name alone, as VitaShell's
    server needs it"""
    folder, name = split(path)
    data = io.BytesIO()
    try:
        ftp.cwd(folder)
        ftp.retrbinary("RETR " + name, data.write)
    except ftplib.error_perm:
        return None
    return data.getvalue()


def write(ftp, path, data):
    folder, name = split(path)
    ftp.cwd(folder)
    ftp.storbinary("STOR " + name, io.BytesIO(data))


def delete(ftp, path):
    folder, name = split(path)
    try:
        ftp.cwd(folder)
        ftp.delete(name)
        return True
    except ftplib.error_perm:
        return False


def remove_tree(ftp, path):
    """The folder at path and everything in it, when it's there"""
    found = entries(ftp, path)
    if found is None:
        return
    for name, (is_folder, _size) in found.items():
        if is_folder:
            remove_tree(ftp, f"{path}/{name}")
        else:
            delete(ftp, f"{path}/{name}")
    parent, name = split(path)
    ftp.cwd(parent)
    ftp.rmd(name)


def upload_file(ftp, source, target):
    folder, name = split(target)
    ftp.cwd(folder)
    with open(source, "rb") as file:
        ftp.storbinary("STOR " + name, file)


def upload_tree(ftp, source, target):
    """The folder source as target, made anew: how many files"""
    make_directory(ftp, target)
    count = 0
    for name in sorted(os.listdir(source)):
        if name.startswith("."):
            continue
        local = os.path.join(source, name)
        if os.path.isdir(local):
            count += upload_tree(ftp, local, f"{target}/{name}")
        else:
            upload_file(ftp, local, f"{target}/{name}")
            count += 1
    return count


def upload_app(ftp, source, target, how):
    if not os.path.isfile(source):
        sys.exit(f"{os.path.relpath(source, REPOSITORY)} is missing: build it first")
    make_directory(ftp, split(target)[0])
    upload_file(ftp, source, target)
    print(f"{os.path.relpath(source, REPOSITORY)} -> {target} ({os.path.getsize(source)} bytes)")
    print(how)


def repository_mods(platform, names):
    """The repository's mods to put on a console: those named, else every one whose mod.json lists the platform"""
    available = sorted(name for name in os.listdir(MODS) if os.path.isfile(os.path.join(MODS, name, "mod.json")))
    if names:
        missing = [name for name in names if name not in available]
        if missing:
            sys.exit(f"Not in mods/: {', '.join(missing)}")
        return names
    chosen = []
    for name in available:
        try:
            with open(os.path.join(MODS, name, "mod.json"), encoding="utf-8") as file:
                platforms = json.load(file).get("platforms", [])
        except (OSError, ValueError):
            continue
        if platform in platforms:
            chosen.append(name)
    return chosen


def upload_mods(ftp, root, platform, names):
    """The repository's mods into the console's mods folder, each replacing the folder of the same name there (and nothing else)"""
    make_directory(ftp, root)
    mods = repository_mods(platform, names)
    for name in mods:
        remove_tree(ftp, f"{root}/{name}")
        count = upload_tree(ftp, os.path.join(MODS, name), f"{root}/{name}")
        print(f"mods/{name} -> {root}/{name} ({count} file{'' if count == 1 else 's'})")
    print(f"{len(mods)} mod{'' if len(mods) == 1 else 's'} uploaded: SELECT (the touch pad on a PS4) in SoundShaper reloads the list.")


def status(ftp, root, repatch, titles):
    """What SoundShaper has on the console: its config, the mods folder, and what is installed for each copy of the game"""
    config = read(ftp, f"{root}/config.json")
    print(f"{root}/config.json: {'missing' if config is None else config.decode('utf-8', 'replace').strip()}")
    found = entries(ftp, root)
    if found is None:
        print(f"{root}: missing (SoundShaper makes it when it starts)")
    else:
        folders = sorted(name for name, (is_folder, _size) in found.items() if is_folder and not name.startswith("."))
        print(f"{root}: {len(folders)} mod folder{'' if len(folders) == 1 else 's'}")
        for name in folders:
            print(f"  {name}")
    for title in titles:
        listed = read(ftp, f"{repatch}/{title}/mods.json")
        if listed is None:
            print(f"{repatch}/{title}: nothing of SoundShaper's")
            continue
        try:
            data = json.loads(listed)
            mods = [f"{mod.get('id')} {mod.get('version')}" for mod in data.get("mods", [])]
            print(f"{repatch}/{title}/mods.json: {data.get('generated_by')}, for {data.get('platform')}: {', '.join(mods) or 'no mods'}")
        except ValueError:
            print(f"{repatch}/{title}/mods.json: not valid JSON")


def fetch(ftp, root, repatch, titles, target):
    """config.json and each copy of the game's mods.json into target, left on the console"""
    os.makedirs(target, exist_ok=True)
    wanted = [(f"{root}/config.json", "config.json")] + [(f"{repatch}/{title}/mods.json", f"{title}-mods.json") for title in titles]
    count = 0
    for path, name in wanted:
        data = read(ftp, path)
        if data is None:
            continue
        local = os.path.join(target, name)
        with open(local, "wb") as file:
            file.write(data)
        print(f"{path} -> {os.path.relpath(local, REPOSITORY)}")
        count += 1
    print(f"{count} fetched" if count else "Nothing to fetch.")
