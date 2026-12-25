# Release checklist

Build and exercise an isolated preview before promoting it. Never publish a pairing kit, personal update, test executable, system snapshot or the contents of a developer build directory.

## Automated checks

1. On Arch with Qt 6 development packages, Python 3.13+ with TLS PSK, uv, LLVM, ImageMagick, Wine and Xvfb, run `bin/bootstrap-xp` and `bin/package`. This builds the normal XP connector and Linux panel, runs Qt, pairing and recovery tests, and produces the archive. Ensure the XP executable stays below 1 MiB.
2. Run `bin/test-install`, `bin/test-xp` and `xvfb-run -a /usr/bin/python3 tests/view_test.py`. The first uses a temporary Linux home. The second uses a temporary Wine prefix with a loopback-only build. It checks startup, upgrade, custom game and backup discovery, interrupted transfer recovery, damaged blocks, duplicate handling, consent and removal.
3. Run `bin/test-system` after installing the matching Linux SDK locally. For Debian 13, run `packaging/test-debian` in a disposable Debian trixie container. The GitHub workflow builds both environments.
4. Run `bin/formats` on x86-64 Arch after packaging. It requires makepkg and checks the AppImage tools against pinned hashes. Only distribute artifacts from a clean build machine. Inspect Arch build metadata before distribution.

## Required physical testing

- [ ] Install on a fresh Windows XP SP3 x86 profile and check sign-in startup, optional firewall scoping and removal. Repeat the upgrade and rollback on a previously paired profile.
- [ ] On real hardware interrupt uploads and downloads, suspend the Linux machine, reboot both peers independently and reconnect Wi-Fi. Compare the original and delivered file digests. Record recovery time from network availability. Target under five seconds for a known offline pair.
- [ ] On an idle 0.6.0 Community pair with the tray running, run `bin/soak > build/soak.jsonl`. This samples process counters each minute for seven days without uploading files or changing XP settings. It fails on missed reads or a connector restart. Check the final peak working set and mean CPU across all processors against 5 MiB and 0.5%. Short runs and Wine memory measurements cannot certify these limits.
- [ ] Test rollback after interrupted updates, low disk space, duplicate names, saves in use and an interrupted final acknowledgement. Keep separate backups throughout.
- [ ] Obtain an independent security review of pairing, local permissions, transfer staging, update integrity and consent. Track remediation and retest. Check third-party licenses and publish checksums before tagging a stable version.

## MCP acceptance

Start with a clean Linux profile. Run **status** with `{}` in the tool console. Verify that optional permissions are off. Grant Screen only for a trusted test pair and request **xp_inspect** with `{"section":"system"}`. Confirm that the data source is live. Revoke all and confirm the same inspection is denied. Repeat after reopening the panel. Keep all permission tests in disposable profiles and leave the user's saved grants unchanged.
