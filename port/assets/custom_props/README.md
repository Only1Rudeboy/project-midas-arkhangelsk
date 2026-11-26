# Custom Facility props

All 39 files in `Models/` are 100% self-authored HQ/LQ 3D prop meshes (`.obj`) and procedural CI4 textures (`.bmp`). They contain zero ROM data.

Props: Remote Mine, Timed Mine (30-tick), Proximity Mine, Film Door Decoder v3, and Facility 6-Minute Bomb v3.1. Each prop has a low-poly mesh and an `*_hq` mesh, plus the CI4 bitmaps those meshes reference. World props use the `chr*` names; held / weapon models use the unprefixed names.

Copy `port/assets/custom_props/Models/*` into `<game_dir>/Data/Models/` to enable every custom Facility prop with this branch's build.

The generators that produced these files live in `port/tools/custom_props/` (`build_bomb6m.py`, `build_decoder.py`, `export_obj.py`, `export_report.json`).
