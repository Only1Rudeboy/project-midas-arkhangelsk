# control_v5 local release checks

No game/SDL initialization; no network or PC installation. Run from the repo:

```sh
sh port/tools/control_v5/test.sh /workspace/ge/control/control_v5_audit /workspace/ge/rom.z64
```

The optional final argument enables extraction of the Control BG from the locally
supplied stock z64 ROM. This uses offsets in `scripts/filelist.u.csv`; it does not
distribute ROM data. The v4 harness runs the production `romfileBgConvert`, applies
the same table relocation as `load_bg_file`, then calls the real Control hook.
The v3/v4 harnesses were previously kept only in external audit directories; they
are now reproducible in-tree. The v1/v2 historical assertions are updated for the
current four-door/four-guard/four-weapon setup, not the older empty-room setup.
All four generations exercise 148- and 141-portal reloads and the shared safety cases.

After committing the source on `train-v1`, build the existing MinGW Release
configuration with ROM fallback disabled, then package it (output must not exist):

```sh
cmake --build /workspace/train_build_win -j4
python3 port/tools/control_v5/package.py /workspace/train_build_win /workspace/ge/control/control_v5_release
```

The installer source is a template: `package.py` pins the built EXE SHA256.
Transfer/installation is a separate, approved parent-agent step. The installer
requires the verified ZIP hash, stops if ProjectMidas is running, backs up EXE/INI,
checks the exact v4 baseline, leaves INI untouched and never starts the game.
