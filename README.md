# RetroBridge Community 0.2.0

A Linux desktop panel and a native Windows XP SP3 x86 tray app for one trusted PC pair. File transfers operate independently of Remote Desktop. This preview has no embedded account, LAN address, pairing key or browser-session integration.

## Linux installation

Extract the Linux archive and run `./install.sh` as your normal desktop user. Launch **RetroBridge Community** from Applications or run `~/.local/bin/retrobridge-community`. This per-user install does not enable background services. It can coexist with the personal edition on Linux. Use a fresh XP user profile without an existing RetroBridge installation.

Use a recent Linux desktop with Qt 6 Quick, Quick Controls Material, layouts, SVG and platform plugins, iproute2, coreutils uv or python3-pip, and system Python 3.13+ with OpenSSL TLS PSK enabled. Binary releases use the build host's Qt and glibc. For older distributions build the Linux panel locally from the source archive with CMake, C++17 and Qt 6.7+ development packages including Test and DBus. The source archive includes the compiled XP companion. On Arch Linux the core dependencies are qt6-base qt6-declarative qt6-svg python uv iproute2 coreutils and optionally qt6-wayland.

## First connection

1. Put both machines on a trusted, isolated LAN. Reserve both IPv4 addresses in DHCP. Use the same subnet. Public addresses, routed connections and loopback are rejected. XP is unsupported. Never forward its ports to the Internet.
2. On XP run `hostname`, `ipconfig` and `echo %USERNAME%` in Command Prompt. Enter those values in the Linux panel. The optional Wake-on-LAN MAC uses six colon-separated pairs.
3. Choose **Create XP setup folder**. Linux selects the local address from its routing table. Check both addresses. Copy the complete **XP Setup** folder to trusted removable storage. The folder is in `~/.local/share/retrobridge-community/XP Setup`. It includes a private 32-byte random key inside RetroBridge.pair. Anyone with that file could impersonate a paired computer. Never publish or email it.
4. On XP, run RetroBridge.exe from that folder. Accept only if the two displayed addresses match your machines. Choose whether to launch on Windows sign-in. Setup creates Desktop and Send To shortcuts. The executable is unsigned. Existing installations are protected from overwrite.
5. If required, use Windows Firewall's Exceptions tab to add TCP 42672 with **Change scope → Custom list** set to the Linux address alone. Keep the firewall enabled. Confirm **XP connector online** on Linux, then remove the setup folder from the USB drive and Linux. Settings → XP setup can regenerate it. The PC must be signed in for the connector to run.

## Using the pair

Drop individual files under 4 GiB onto the Linux panel or into `~/RetroBridge Files/To XP`. Files arrive in My Documents → RetroBridge → Inbox. On XP, choose Send To → RetroBridge or drop files on the Transfers page. They arrive in `~/RetroBridge Files/From XP`. Name collisions never replace existing files. Rename conflicting uploads. Sync runs while the panel is open. The optional tray continues after the panel closes.

The Games tab detects eight preset desktop shortcuts. Backups cover four preset game folders under Program Files. Every 30 minutes changed saves are copied into dated folders in `~/.local/share/retrobridge-community/Backups`. Review prior saves manually before restoring. This is not a full PC backup. Restart and shutdown requests give the XP user 60 seconds to run `shutdown -a`.

Optional features:

* **Tray** requires systemd user services, GTK 3, PyGObject, Ayatana AppIndicator and xdg-utils. After pairing, run `systemctl --user enable --now retrobridge-community.service`.
* **Remote Desktop** requires XP Professional with RDP enabled and firewalled to the Linux IP, FreeRDP 3, Zenity and a password-protected XP account. Open the paired connector first. The first RDP certificate is trusted on first use. The XP console may lock. RDP redirects the entire RetroBridge Files directory read/write. Keep private files and symlinks out of it. Clipboard sharing is off by default.
* **Private session** requires a saved login via secret-tool and a Secret Service keyring, systemd user services, Xvfb, xauth, xvfb-run, Xlib for Python, GTK 3, PyGObject and Cairo. The viewer starts in view-only mode. Closing it leaves the session running until disconnected.
* **Wake** needs a configured MAC and hardware support. Wireless adapters often cannot wake.

## Remove or pair again

Close the Linux panel, stop any private session and disable the optional tray. Forget the saved password in Settings before retiring a pair. Exit RetroBridge from the XP tray. On XP remove only RetroBridge.exe in the SendTo folder, the RetroBridge desktop and Startup shortcuts, and RetroBridge.pair in the user's Local Application Data directory. Remove the scoped firewall exception if no longer used. Keep My Documents → RetroBridge for your files. On Linux move both `~/.local/share/retrobridge-community` and `~/RetroBridge Files` to a private backup location before reopening the app for a fresh pairing. Do not mix queues or keys between peers. To uninstall the Linux application, remove only the files listed under app/ in the release manifest from ~/.local.

## Development

Build the XP companion with `bin/bootstrap-xp` (Arch) and `bin/xp`. The latter also works with a system i686 MinGW toolchain, clang, llvm-windres, ImageMagick, curl and bsdtar. The TLS build pins Mbed TLS 3.6.8 and checks the archive digest. Run `bin/build`, `ctest --test-dir build`, `/usr/bin/python3 tests/pair_test.py`, `xvfb-run -a /usr/bin/python3 tests/view_test.py` and `bin/test-xp` (Wine and Xvfb). The test connector binds only to loopback. `bin/package` builds the Linux archive with the XP binary and no profiles. Distribution is subject to the included MIT and Mbed TLS licenses.

## MCP client and agent integration

The Linux installer uses uv or system pip to install the hash-pinned official MCP Python SDK and dependencies into an application-local directory. Internet access is needed at install time. The XP connector has no MCP runtime dependency.

Open **Agent access · MCP** on the pairing screen or dashboard, or run `~/.local/bin/retrobridge-community --agents`. The built-in client uses the SDK to negotiate a local stdio connection, discover tools, read resources, retrieve prompts and call tools with JSON arguments. It connects only to RetroBridge's own server. Choose **Existing installation** for the original personal edition on Linux. No re-pairing or XP upgrade is required for that option.

Copy the configuration on **Connect an agent** to any local stdio MCP host. The server command is the absolute path to `~/.local/bin/retrobridge-mcp`. Use no arguments for the Community pair. The optional `--classic` argument targets the original pair instead. A server instance cannot switch connections through a tool. No ports are opened for MCP. Some hosts discover newly configured tools only in a new session.

| Permission | Tools |
| --- | --- |
| Always readable | status, check_connection, games, transfers, backup_history |
| Operations | sync_files, backup_saves, launch_game, wake |
| Screen | screenshot |
| Input | private_session, pointer, press_key, type_text |
| Power | power_request with a separate Zenity confirmation |

Read-only results include queue filenames, game titles and backup dates. The resource is `retrobridge://local/status`. The prompt is `health_check`. For example, select **Tool console**, choose **status**, and run with `{}`. Try **pointer** with `{"action":"move","x":400,"y":250}` only when you intend to move the private pointer. Coordinates are from the top left of the 1280 × 800 private display. Text input accepts short basic labels and uses physical keys. Keyboard layout differences can affect punctuation. Do not send passwords, account tokens or other secrets through tools.

Permissions are off by default. Choose a connection, tick the required groups and click **Allow for 15 minutes**. **Revoke all** blocks new privileged requests. Closing the panel leaves the timed grants active. Existing transfers or power requests are not cancelled. A permission applies to all local MCP clients for that pair. The policy controls the MCP interface and does not sandbox programs that can already run commands or edit files as the same Linux user. Only use trusted agents. Desktop control allows consequential changes to XP and exposes whatever is visible there. The server does not offer a shell, arbitrary filesystem paths, keyring access or clipboard access. Screen and input require an already configured private session. There is no fallback to the host pointer. Power approval requires a graphical Linux session with Zenity.

Test the installed protocol using `/usr/bin/python3 tests/mcp_test.py ~/.local/lib/retrobridge-community/protocol.py`. The test uses a disposable home. Desktop tests must run only under a disposable Xvfb server.
