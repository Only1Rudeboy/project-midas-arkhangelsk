# Custom Facility props

All 39 files in `Models/` are 100% self-authored HQ/LQ 3D prop meshes (`.obj`) and procedural CI4 textures (`.bmp`). They contain zero ROM data.

Props: Remote Mine, Timed Mine (30-tick), Proximity Mine, Film Door Decoder v3, and Facility 6-Minute Bomb v3.1. Each prop has a low-poly mesh and an `*_hq` mesh, plus the CI4 bitmaps those meshes reference. World props use the `chr*` names; held / weapon models use the unprefixed names.

Copy `port/assets/custom_props/Models/*` into `<game_dir>/Data/Models/` to enable every custom Facility prop with this branch's build.

The generators that produced these files live in `port/tools/custom_props/` (`build_bomb6m.py`, `build_decoder.py`, `export_obj.py`, `export_report.json`).

## Mine sound (Remote and Timed Mine)

- Copy `Data/Sounds/remote_mine_beep.wav` from this branch to `<game_dir>/Data/Sounds/remote_mine_beep.wav` (create the `Sounds` folder next to `Models`).
- Remote Mine: this recorded beep plays unchanged on every LED chase step (every 0.19 s). It follows the distance, the left/right position and the SFX volume, at the same loudness as the old tick.
- Timed Mine: the same beep is its countdown tick (30 ticks, faster and faster, pitch rising over the last 2 seconds).
- Proximity Mine: unchanged (built-in arming tick, chirp and sonar ping).
- If the file is missing or not a 16-bit PCM wav, the game falls back to the built-in synthesised tick. The log then says `ge: mineprops: Data/Sounds/remote_mine_beep.wav not found - synth tick fallback`; when found it says `... loaded: 22050 Hz 1ch -> 2507 samples ...`.
- The models need `hd_models=1` in `midas.ini` `[display]` (default). `hq_mode=1` uses the `*_hq` meshes.
- `port/tools/minebeep/cut_beep.py` re-creates the wav from the original recording (first beep cut 1:1, 2 ms fades, resampled to 22050 Hz).
- Uninstall: delete `Data/Sounds/remote_mine_beep.wav` (synth tick again) and the mine files in `Data/Models` (original N64 mines).

## Mine models and textures – free to use

The Remote Mine, Timed Mine and Proximity Mine models (`*remotemine*.obj`, `*timedmine*.obj`, `*proximitymine*.obj`)
and their textures (`mine_*.bmp`) were made for Project Midas by Rudeboy. Anyone may use, modify and share them in their
own mods – no permission or credit required.
