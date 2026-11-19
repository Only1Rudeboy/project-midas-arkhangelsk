# control_v6 release tooling

Read CHANGELOG_control_v6.md for the verified scale root cause and exact v5 EIP decode.
Offline tests: `sh port/tools/control_v6/test.sh /workspace/ge/rom.z64 /tmp/v6-tests`.
Package committed source after Windows Release build:
`python3 port/tools/control_v6/package.py /workspace/train_build_win /workspace/ge/control/control_v6_release`.
Never run the game or install without a separate approved install step. Installer
requires the transferred ZIP SHA256; backs up v5 EXE + unchanged INI in
`D:\GoldenAi\ge_control\v6\backup_before`; archives verified payload and JSON.
Only its own v6 transfer files are cleaned up after successful install.
