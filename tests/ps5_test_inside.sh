#!/bin/bash
# tests/ps5_test.sh's part inside Docker: build, or one group of the tests
set -u
B=/src/ps5/build; mkdir -p /app0 /tmp/b; cp $B/PPSA77428/font.ttf /app0/; cd /tmp/b
if [ "$1" = build ]; then
Z=$B/deps/zlib-1.3.1; I="-I/src/ps4/src -I/src/shared/app -I/src/shared/src -I$Z -I$B/deps/stb -I/src/ps5/third_party -I$B"
V=$(cat /src/VERSION)
/usr/bin/clang++-18 -std=c++20 -O1 -w -rdynamic /src/tests/ps5_loader.cpp -ldl -o loader &
for f in /src/shared/src/*.c /src/ps4/src/canvas_ps4.c /src/ps4/src/text_ps4.c /src/tests/preview_main.c \
  $Z/{adler32,crc32,deflate,inffast,inflate,inftrees,trees,zutil,compress,uncompr}.c; do
  /usr/bin/clang-18 -O2 -w -std=gnu11 -DPREVIEW_PS5 -DSOUNDSHAPER_PS4 -DSOUNDSHAPER_VERSION="\"$V\"" -DFONT_PATH='"/app0/font.ttf"' $I -c "$f" -o "$(basename "$f" .c).o" & done
/usr/bin/clang-18 -O2 -w -std=gnu11 -DSOUNDSHAPER_PS4 -DSOUNDSHAPER_VERSION="\"$V\"" -Dmain=app_main $I -c /src/shared/app/app.c -o app.o &
wait
/usr/bin/clang-18 ./*.o -lm -o preview && [ -x loader ] || exit 1
mkdir -p /results/bin && cp preview loader /results/bin/
mkdir -p /data /tmp/o; cp -r /root-data /data/soundshaper; rm -rf /data/soundshaper/psarcs; mkdir -p /data/soundshaper/psarcs
./preview /data/soundshaper /tmp/o CROSS DOWN DOWN DOWN CROSS START CIRCLE > /dev/null || exit 1
[ -f /data/soundshaper/psarcs/CUSA00090/patch_data002.psarc ] && cp -r /data/soundshaper/psarcs /results/bin/one || exit 1
exit
fi
cp /results/bin/preview /results/bin/loader . || exit 1
failed=0
good() { echo "ok    $1"; }
bad() { echo "WRONG $1"; failed=1; }
# fresh <name>: /data/soundshaper anew
fresh() { rm -rf /data/soundshaper; mkdir -p /data; cp -r /root-data /data/soundshaper; rm -rf /data/soundshaper/psarcs /data/soundshaper/out; }
run() { local name=$1; shift; mkdir -p /results/$name; timeout 100 ./loader $B/soundshaper.elf $B/imports.txt /results/$name "$@" > /results/$name/log.txt 2>&1; local code=$?
  [ $code = 0 ] || bad "$name ended with $code: $(tail -1 /results/$name/log.txt)"; }
same() { local name=$1; shift
  fresh; run $name "$@"; rm -rf /tmp/ours; cp -r /data/soundshaper/psarcs /tmp/ours
  fresh; mkdir -p /data/soundshaper/psarcs /results/$name-computer; ./preview /data/soundshaper /results/$name-computer "${@/STICK_/}" > /dev/null || bad "the computer's build failed"
  if diff -r /tmp/ours /data/soundshaper/psarcs > /tmp/diff; then good "$name: the same files installed ($(find /tmp/ours -type f | wc -l))"; else bad "$name: $(head -3 /tmp/diff)"; fi
  if diff -r -x log.txt /results/$name /results/$name-computer > /tmp/diff; then good "$name: the same screens, pixel for pixel ($(ls /results/$name/*.ppm | wc -l))"
  else bad "$name: other screens: $(head -3 /tmp/diff)"; fi
  tail -1 /results/$name/log.txt; }
install() {
same install CROSS DOWN DOWN DOWN CROSS START CIRCLE STICK_DOWN STICK_DOWN STICK_UP TRIANGLE CIRCLE
[ -f /tmp/ours/CUSA00090/patch_data003.psarc ] && good "the start screen is installed" || bad "no start screen"
cp -r /tmp/ours /results/installed
}
choices() {
# Categories, a mod's screenshot beside the list once it has been selected for a moment, its details, and the menu
same browse R R $(yes DOWN | head -6) $(yes WAIT | head -8) TRIANGLE CIRCLE CROSS L CROSS L L SELECT CROSS UP
# Installed, then chosen away again: everything of ours goes
fresh; run off CROSS START CIRCLE CROSS START CIRCLE
grep -q "^== done" /results/off/log.txt && [ -z "$(find /data/soundshaper/psarcs -name '*.psarc')" ] && good "nothing left once no mods are chosen" || bad "left: $(find /data/soundshaper/psarcs -type f)"
# A press the system took is not the app's
fresh; run system SYSTEM SYSTEM START; grep -q "^== done" /results/system/log.txt && [ -z "$(find /data/soundshaper/psarcs -name '*.psarc')" ] && good "the system's presses are left alone" || bad "took the system's press"
}
failures() {
for f in screen memory buffers pad network server; do fresh; FAKE_FAIL=$f run fail-$f DOWN; grep -h 'message:\|^==' /results/fail-$f/log.txt | sed "s/^/      $f: /"; done
fresh; rm -rf /data/soundshaper/game; run no-game DOWN; tail -1 /results/no-game/log.txt
rm -rf /data/soundshaper; echo x > /data/soundshaper; run no-folder DOWN; tail -1 /results/no-folder/log.txt; rm -f /data/soundshaper
}
download() {
# Folders the console does not list through opendir, or not at all
for f in opendir readdir; do
  fresh; FAKE_FAIL=$f run no-$f CROSS DOWN DOWN DOWN CROSS START CIRCLE
  if diff -r /results/bin/one /data/soundshaper/psarcs > /tmp/diff 2>&1; then good "without $f: the same files installed"; else bad "without $f: $(head -2 /tmp/diff)"; fi
  grep -h 'way' /results/no-$f/log.txt | sed 's/^/      /'
done
# A mod from the server, downloaded and unpacked
fresh; mkdir -p /tmp/server; python3 -I - <<'P'
import hashlib, json, os, shutil, zipfile
folder = "/data/soundshaper/mods/album-wrap"; about = json.load(open(folder + "/mod.json"))
with zipfile.ZipFile("/tmp/mod.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for at, _, files in os.walk(folder):
        for f in files: z.write(os.path.join(at, f), os.path.relpath(os.path.join(at, f), folder))
shutil.copytree(folder, "/tmp/wanted"); shutil.rmtree(folder); data = open("/tmp/mod.zip", "rb").read(); i = "01a1dc0f-fe4e-7d78-a43f-b1958493db71"
mod = {"id": i, "name": about["name"], "modId": "album-wrap", "version": 2, "author": "metra", "description": "x", "category": "qol", "platforms": ["ps4"], "dependencies": [],
       "uploader": {"username": "someone"}, "fileSize": len(data), "sha256": hashlib.sha256(data).hexdigest(), "downloads": 1, "approved": True, "screenshotCount": 0}
page = json.dumps({"listInformation": {"totalItems": 1, "nextPageIndex": None}, "statusCode": 200, "success": True, "data": [mod]})
open("/tmp/server/_api_v1_mods_platform=ps4&orderBy=name&descending=false&count=100&from=0", "w").write(page)
open(f"/tmp/server/_api_v1_mods_id_{i}_download", "wb").write(data)
P
FAKE_SERVER=/tmp/server run download $(yes DOWN | head -60) CROSS CIRCLE
if diff -r /tmp/wanted /data/soundshaper/mods/album-wrap > /tmp/diff 2>&1; then good "a mod downloaded and unpacked whole"; else bad "download: $(head -2 /tmp/diff)"; grep GET /results/download/log.txt; fi
rm -rf /data/soundshaper/mods/album-wrap; FAKE_FAIL=folders FAKE_SERVER=/tmp/server run no-folders CROSS CIRCLE CROSS CIRCLE
if ls /data/soundshaper/mods | grep -q album-wrap || grep -q download /results/no-folders/log.txt; then bad "downloaded into a folder it cannot list"; else good "nothing downloaded when folders cannot be listed"; fi
grep -h 'way' /results/no-folders/log.txt | sed 's/^/      /'
}
"$1"
chmod -R a+rwX /results
exit $failed
