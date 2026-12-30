# What makes a PS5 app

The PS5 payload SDK links payloads. These turn the linked SoundShaper into a PS5 app (`eboot.bin`) and make the `libc.prx` every app needs, with no file of Sony's. They run on the building machine, apart from `app_crt.cpp`, which starts the app.

From [ps5-native-app-boilerplate](https://github.com/drakmor/ps5-native-app-boilerplate), version 470695e, Copyright (C) 2026 BlackBearReloaded, GPL-3.0-or-later ([../LICENSE](../LICENSE)). SoundShaper's changes:

- `sce_module_writer.cpp`: an app with constant tables of pointers (`.data.rel.ro`) had its function table shifted, and crashed.
- `app-symbols.map`: nothing of the app's is exported, as the app has its own `malloc`.
- `check_elf.py` is new: every build checks that each byte, address and import of the finished app is where the linker put it.
