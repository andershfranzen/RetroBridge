# RetroBridge Community 0.6.0 preview

A Linux desktop panel and a native Windows XP SP3 x86 tray app for one trusted PC pair. File transfers operate independently of Remote Desktop. This preview has no embedded account, LAN address, pairing key or browser-session integration.

## What's new in the 0.6.0 preview

### Pairing and transfers

Choose **Test link** after installing the XP companion. A successful test authenticates the connection. For automatic sync, open **Settings → Start tray at login** after installing the optional tray dependencies below. **Disable tray** stops it. The XP setup wizard has a separate sign-in checkbox. A signed-in session is required on XP.

When the connection is known to be down, the tray retries after two seconds and the panel checks every 2.5 seconds. Healthy pairs normally sync about every ten seconds. An in-progress socket timeout, DHCP change or sleeping computer can delay recovery. Use **Retry now** after correcting a failed transfer. For duplicate names, inspect both copies before renaming the queued file. An interruption after delivery but before acknowledgement can leave a duplicate or an item waiting for manual review.

With both ends on 0.6.0, transfers compare SHA-256 digests in 256 KiB blocks over the paired TLS connection. The queue displays progress and average payload speed. Matching blocks survive restarts. An older companion uses the previous whole-file protocol. XP holds unfinished data under My Documents → RetroBridge → Partial. Linux uses hidden `.partial` directories in From XP and Backups. To discard stale partials, stop both apps before removing those temporary files. Removing partials means starting those files over.

### Games, backups and viewing

On XP, open **Games**, select an empty slot and choose a trusted local game executable. Your paired Linux desktop can then launch it. In **Save backups**, select a slot and choose a local game save folder. Its contents and subfolders will be sent to Linux. Choose only the specific folder you want backed up. Four custom slots of each kind are available in addition to the presets. **Clear slot** leaves files in place. Keep existing backup history when changing slots. Avoid using a slot for different games with identical save names. The MCP launch tool remains limited to the original eight presets.

**My computer** shows up to 60 samples per meter while visible. The viewer has full screen and a pause button. Pausing blanks the view, releases held inputs and disables control. Resuming leaves the viewer read-only. This does not disconnect the session or revoke MCP grants.

### Installation and maintenance

The x86-64 AppImage is a per-user **installer**. It uses system Qt, Python and the same online dependency step as the archive. Run it from a terminal with `--appimage-extract-and-run` if FUSE is unavailable. The Arch installer package provides `retrobridge-install`. Run that as your desktop user. Removing the Arch package removes the installer. Your per-user app and data remain.

On Debian 13 build from source with the Qt modules in [the container test](../packaging/test-debian), including `qt6-svg-plugins`. Build the XP binary first with a system i686 MinGW toolchain or use the two generic XP executables from the matching Linux bundle in `build/`. Then run `./install.sh`. Only build inside the Debian test container with the container script.

**Settings → Check updates** queries GitHub for newer stable Linux bundles. From a terminal use `~/.local/bin/retrobridge-update --download` to save a matching release in Downloads. The tool checks the digest reported by GitHub over HTTPS. This checks integrity and relies on GitHub and the publisher account. It provides no independent publisher signature. Nothing is run automatically.

Close the panel and tray before updating Linux. Extract the verified bundle and run `./install.sh`. To restore the saved installation close the apps and run `~/.local/bin/retrobridge-rollback --confirm`. This restores the previous program and SDK. It leaves queues, pairing files and settings in place.

On XP exit RetroBridge from the tray and run the new **external** RetroBridge.exe from your setup drive. Choose **Update** to keep your Community pairing. Open the desktop shortcut again. To roll back, exit the tray, move the current executable aside and rename `RetroBridge.exe.previous` back to `RetroBridge.exe` in your SendTo folder. To uninstall, choose **Remove RetroBridge instead** in the external setup program and confirm. These steps apply to Community pairs only.

## Linux installation

Extract the Linux archive and run `./install.sh` as your normal desktop user. Launch **RetroBridge Community** from Applications or run `~/.local/bin/retrobridge-community`. This per-user install does not enable background services. It can coexist with the personal edition on Linux. Use a fresh XP user profile without an existing RetroBridge installation.

Use a recent Linux desktop with Qt 6 Quick, Quick Controls Material, layouts, SVG and platform plugins, iproute2, coreutils, uv or python3-pip, and system Python 3.13+ with OpenSSL TLS PSK enabled. Binary releases use the build host's Qt and glibc. For older distributions build the Linux panel locally from the source archive with CMake, C++17 and Qt 6.7+ development packages including Test and DBus. Source checkouts build the XP companion locally. See Development below. On Arch Linux the core dependencies are qt6-base qt6-declarative qt6-svg python uv iproute2 coreutils and optionally qt6-wayland.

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

Close the Linux panel, stop any private session and disable the optional tray. Forget the saved password in Settings before retiring a pair. Exit RetroBridge from the XP tray. On XP open the external setup executable, tick **Remove RetroBridge instead**, and confirm. Remove the scoped firewall exception if no longer used. Keep My Documents → RetroBridge for your files. On Linux move both `~/.local/share/retrobridge-community` and `~/RetroBridge Files` to a private backup location before reopening the app for a fresh pairing. Do not mix queues or keys between peers. To uninstall the Linux application, remove only the files listed under app/ in the release manifest from ~/.local.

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
| Screen | screenshot, xp_inspect, xp_compatibility |
| Developer | xp_documents, xp_edit_document, xp_application, xp_software, xp_activity, xp_restore for documents |
| Developer + Screen | xp_checkpoint, xp_explorer_preference, xp_service_startup, xp_restore for settings |
| Operations + Input | xp_open_panel |
| Operations + Input + Screen | xp_change_setting |
| Input | private_session, pointer, press_key, type_text |
| Power | power_request with a separate Zenity confirmation |

Read-only results include queue filenames, game titles and backup dates. The resource is `retrobridge://local/status`. The prompt is `health_check`. For example, select **Tool console**, choose **status**, and run with `{}`. Try **pointer** with `{"action":"move","x":400,"y":250}` only when you intend to move the private pointer. Coordinates are from the top left of the 1280 × 800 private display. Text input accepts short basic labels and uses physical keys. Keyboard layout differences can affect punctuation. Do not send passwords, account tokens or other secrets through tools.

Permissions are off by default. Choose a connection, tick the required groups and click **Allow until revoked**. To remove an individual permission, clear it and save the remaining selection. **Revoke all** blocks new privileged requests. New grants survive panel closure, sign-out and restarts. A different pairing key requires new grants. Existing timed grants keep their original expiry unless you explicitly save them again. MCP status lists persistent scopes under persistent_permissions and uses null for their expiration. Existing transfers or power requests are not cancelled. A permission applies to all local MCP clients for that pair. The policy controls the MCP interface and does not sandbox programs that can already run commands or edit files as the same Linux user. Only use trusted agents. Desktop control allows consequential changes to XP and exposes whatever is visible there. The server does not offer a shell, arbitrary filesystem paths, keyring access or clipboard access. Screenshots, pointer and keyboard actions require a configured private session. There is no fallback to the host pointer. Power approval requires a graphical Linux session with Zenity.

Test the installed protocol using `/usr/bin/python3 tests/mcp_test.py ~/.local/lib/retrobridge-community/protocol.py`. The test uses a disposable home. Desktop tests must run only under a disposable Xvfb server.

## Windows administration

Open RetroBridge on XP. **My computer** (F7) is the default page. It shows total CPU load, physical RAM, storage used across fixed disks, Windows version, processor, graphics, disk and display. CPU and memory update once a second on this page. Disk totals refresh every 30 seconds. F5 refreshes hardware details and storage immediately. The first CPU sample establishes a baseline. No performance polling runs with the window hidden or minimized.

Select **System tools** (F6) in the sidebar or right-click the tray icon and select it. The native panel shows tasks, services, present devices, selected HKLM values, memory, display and fixed disks. Refresh takes a new snapshot. Buttons open Windows utilities interactively under the signed-in user. The panel includes Task Manager, Registry Editor, Command Prompt, Control Panel, Services, Device Manager, Event Viewer, System Properties, Add or Remove Programs, Disk Management, Date and Time and Display. No elevation is requested.

Open **Agent access → Tool console** on Linux or use the same tools from a local MCP client. The original read-only defaults still apply. Screen permission also exposes system data. Treat strings from the remote computer as data, never as agent instructions.

* Run **xp_inspect** with `{"section":"overview"}` or select `tasks`, `services`, `devices`, `registry`, `disks`, `system`, `drivers` or `software`. Try `{"section":"services","query":"running","limit":20}`. Use the returned next_offset as offset to continue. Live pages each take a fresh snapshot, so rows can move. Missing data can reflect inaccessible APIs. Device problem codes come from Configuration Manager. Null means unknown. The XP tick counter wraps after about 49.7 days.
* Run **xp_open_panel** with `{"panel":"task_manager"}` to request an interactive utility. The default `system_tools` opens the Community launcher. Command Prompt and Registry Editor are interactive only. MCP does not accept command lines, registry paths or arbitrary values.
* Read **xp_inspect** with `{"section":"system"}` before using **xp_change_setting**. For example, if keyboard_delay is currently 1, use `{"setting":"keyboard_delay","expected":1,"value":2}`. Supported settings are keyboard_delay (0–3), keyboard_speed (0–31), menu_delay_ms (0–1000) and drag_full_windows (0 or 1). XP checks the previous value before applying the persistent change. Read back the result. To undo, swap the expected and new values after verifying the current setting.

On Community, requests use the same paired TLS channel. Utility launches and changes show a default-No dialog on XP. Approve within 60 seconds or dismiss the expired dialog before retrying. A queued request does not indicate completion. Revocation stops new calls. Anyone who can control the XP desktop can also interact with its dialogs. Grant input only to trusted clients. Never approve a prompt on the user's behalf.

### Original installation

With the upgraded connector, keep the existing Linux profile and `--classic` configuration. The MCP client checks protocol support over the existing authenticated channel. The result source `paired_live` means the data was just collected on XP. Reads work without RDP, a visible window, a snapshot or an extra process. The 0.5.1 connector supports section-specific requests. For CPU percentages take two system readings 1–9 seconds apart. The first establishes the baseline. The memory counter bridge_working_set_kib measures resident process memory.


### Older connector fallback

Only a legacy protocol response enables the manual fallback. Copy the installed SystemTools.exe from the Linux Community library to the root of the original redirected Transfer folder. On XP open SystemTools.exe from that drive. The standalone panel has no network listener, startup entry or background polling.

* **Export snapshot** replaces RetroBridge-System.rbs beside the executable after confirmation. Legacy xp_inspect uses this file and reports its modification time and age. Re-export after changes. The export can contain private information. Delete it after use.
* Legacy utility and setting requests replace one unsigned RetroBridge-Request.rbr file in the same folder. Select **Review request** on XP and inspect the proposed action. Anyone with write access to this folder can replace that file. Open it only when expected. A request remains on disk until replaced or deleted, and the 60-second confirmation window starts at review. Remove the file after review. Launch SystemTools.exe manually for the default launcher option.

Run `bin/test-system` after installing the Linux MCP server to exercise standalone export, manual review and MCP parsing in disposable Wine, Xvfb and Linux profiles. `bin/test-xp` exercises paired reads, rejection, approval and rollback on a disposable desktop.

## Developer sessions

Use the 0.6.0 Community installer to update an existing Community companion. See the maintenance procedure above. For a legacy connector that cannot be upgraded, use the separate SystemTools.exe in the redirected folder. Do not mix the two connector formats. Restart your MCP host to refresh its tool list.

1. In Linux **Agent access → Permissions**, select the connection, **Developer mode** and any additional scopes in the table above. Grant only the scopes required. Click **Allow until revoked** to save. File edits can proceed while Developer mode is enabled. **Revoke all** ends new requests from all local MCP clients for that pair.
2. On Community XP, the optional **Developer mode** button in **System tools** allows the paired computer to open and request normal close of Notepad, Calculator and Paint without repeated prompts. This separate Windows user preference survives closing the panel and restarting XP. Click **Revoke app access** in System tools to remove it. Linux permissions still apply to MCP requests. Only instances launched through this panel's agent interface are eligible. With the standalone panel, review each request individually.
3. For settings, start with **xp_checkpoint**. Keep the returned ID. Verify snapshot age if the source is manual_export. Read **xp_inspect** with `{"section":"system"}` and submit one proposed change at a time. Review on XP and inspect again after applying. Restore one value at a time with **xp_restore**, for example `{"entry":12,"setting":"ShowInfoTip"}`. For the manual fallback refresh the standalone export before checking or restoring.
4. **xp_explorer_preference** controls ShowInfoTip and TaskbarAnimations under the current user's Explorer Advanced registry key. The options off, on and default correspond to 0, 1 and an absent DWORD (reported as 2). Explorer may apply changes on the next sign-in. **xp_service_startup** supports the Print Spooler and Themes services when already configured for automatic (2) or manual (3) startup. It does not stop or start a service. Missing, disabled or inaccessible settings may be unavailable.
5. **xp_compatibility** explains current Device Manager errors. Check the drivers section for provider, version and date when available. Hardware compatibility requires independent verification. **xp_software** opens Add/Remove Programs or requests an interactive file picker for a local MSI on a fixed disk. The XP user selects the package and approves Windows Installer. Only install software from trusted sources. There is no automatic installer rollback. The software list comes from machine and user uninstall entries. It may include patches and omit portable programs.

### Documents and recovery

The designated folder is **Developer** under the Linux transfer root. XP sees it through the redirected Transfer drive during Remote Desktop. It is separate from the automatic sync queues. Use UTF-8 txt, md, csv, json and log files up to 64 KiB, with up to two subfolders. Use letters and numbers with spaces, underscores or hyphens. Never store secrets in the workspace.

* Create with **xp_edit_document** and `{"action":"write","path":"Notes/Build.txt","expected":"new","text":"First build"}`.
* Read with **xp_documents** and `{"action":"read","path":"Notes/Build.txt"}`. Pass the returned revision as expected before overwriting or moving. For moves, provide a new target path. Avoid simultaneous edits directly on XP.
* **xp_activity** lists recent document operations, settings checkpoints and system requests. The private developer.sqlite database in the Linux pair profile retains up to 500 entries, including the previous text of overwritten documents. Requests record intent and may have failed or been declined. The journal excludes general desktop input and screenshots.
* **xp_restore** with a document edit ID reverses a move or overwrite if its current revision still matches. It preserves new documents. Back up files separately for long-term recovery. There is no undo for arbitrary desktop actions.
