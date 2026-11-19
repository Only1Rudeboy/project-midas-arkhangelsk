# surbunk native tools (offline, read-only on ROM data)
- sbrom.py   reads stock files from /workspace/ge/rom.z64 via scripts/filelist.u.csv (bg rooms/portals, stan tiles+links)
- sbdata.py  Surface (sevx) / Bunker 1 (sev) data; BG+stan ROM-backed, setup pads from asset C (P3: ROM)
- sbmap.py   the combined map: T (Bunker auth -> Surface auth, live 1:1, R180), dropped rooms, room id map
- sbcheck.py P0 report + checks (exit 1 on issues); output p0_report.txt
- sbgeo.py   stock room triangles (bunker3/bgroom.py on the asset C; DLs checked == ROM)
- sbgen.py   P1 generator: G1 ledge, connector CE/R1/R2/CW (mesh + stan), H hole column, edits -> build/sbgen.json
- sbasm.py   assembles the combined stan like the runtime (order + FNV)
- sbverify.py combined-stan checks (links, reciprocity, heights, one-way funnel, connectivity, portals)
- sbemit.py  -> port/src/port_surbunk_geo.h
Run: python3 sbcheck.py && python3 sbgen.py && python3 sbverify.py && python3 sbemit.py
