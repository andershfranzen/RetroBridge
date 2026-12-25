![RetroBridge • Linux + Windows XP](docs/assets/bridge.png)

<div align="center">

**Give your Windows XP rig a home on your Linux desktop.**

[Project page](https://andershfranzen.github.io/RetroBridge/) · [Download 0.5.1](https://github.com/andershfranzen/RetroBridge/releases/tag/v0.5.1) · [Setup guide](docs/guide.md) · [MCP permissions](docs/guide.md#mcp-client-and-agent-integration)

</div>

RetroBridge pairs one Linux desktop with one Windows XP SP3 **32-bit** PC on your local network. Drop a patch onto the Linux panel, open it in the XP Inbox, then right-click a save on XP to send it back. File transfers work even with Remote Desktop turned off.

> [!IMPORTANT]
> **Community preview · 0.5.1** — Windows XP is unsupported. Use a trusted, isolated LAN with stable addresses. Keep XP off the Internet and never forward its ports. Back up files you care about before testing.

## Testing 0.6.0

This development version adds resumable, verified transfers, a native XP setup and maintenance wizard, hardware history, custom game and save slots, and Linux rollback. The linked 0.5.1 download predates these changes. See the [preview guide](docs/guide.md#whats-new-in-the-060-preview) and [release checklist](docs/release.md).

## Inside the bridge

| On your desk | What you can do |
| --- | --- |
| **Linux panel** | Send files, check the queue, launch supported games and back up saves from four preset folders. |
| **Native XP companion** | Press **F7** for live CPU, RAM, disk usage and hardware specs. Press **F6** for tasks, services, devices and Windows utilities. Performance polling stops when hidden. |
| **Private desktop** | With XP Professional and FreeRDP 3, open a separate desktop viewer with its own pointer. The XP console may lock. |
| **Local MCP** | Check status from the built-in client or a compatible agent. Grant optional controls per pair and revoke them in the Linux panel. |

<p align="center"><img src="docs/assets/monitor.png" width="746" alt="The native My computer panel with CPU, RAM, fixed disks and hardware details"><br><em>My computer in a Wine test session with a sample PC name.</em></p>

## Make your first transfer

1. **Prepare Linux.** Use a recent x86-64 distribution with Qt 6 Quick and Controls, SVG, Python 3.13+ with TLS PSK, uv or pip, iproute2 and coreutils. [Download the Linux bundle](https://github.com/andershfranzen/RetroBridge/releases/download/v0.5.1/RetroBridge-Community-0.5.1-x86_64.tar.gz). It includes the XP companion. In your download folder, run as your desktop user with Internet access for the Linux dependencies.

   ```sh
   tar -xzf RetroBridge-Community-0.5.1-x86_64.tar.gz
   cd RetroBridge-Community-0.5.1-x86_64
   ./install.sh
   ~/.local/bin/retrobridge-community
   ```

2. **Identify XP.** Reserve both IPv4 addresses on the same subnet. In XP Command Prompt run `hostname`, `ipconfig` and `echo %USERNAME%`. Enter the computer name, IPv4 address and username in the Linux panel.
3. **Pair once.** Click **Create XP setup folder**. Copy the entire **XP Setup** folder to a trusted USB drive. On XP run the unsigned **RetroBridge.exe** and check both addresses before accepting. If needed, allow TCP 42672 in Windows Firewall only from the Linux IP. Once online, delete the setup copies from USB and Linux. Keep the installed pairing key private.
4. **Send a test file.** Keep the Linux panel open and drop a small file into `~/RetroBridge Files/To XP`. Open **My Documents → RetroBridge → Inbox** on XP. To go back, right-click a file on XP and choose **Send To → RetroBridge**. Look in `~/RetroBridge Files/From XP`.

Each file must be under 4 GiB. If a name already exists, rename the incoming file. For background sync, enable the [optional tray](docs/guide.md#using-the-pair).

## Try the MCP client

Open **Agent access → Tool console**, select **status** and send `{}`. The default tools can read status, filenames, game titles and backup dates. **Connect an agent** provides the local stdio configuration. Optional grants apply to all local MCP clients for that pair and persist until revoked. Read the [permissions table](docs/guide.md#mcp-client-and-agent-integration) before enabling input or screen access.

## Build and contribute

The [development guide](docs/guide.md#development) covers Linux builds, cross-compiling the XP app, and tests under Wine. GitHub's automatic source archives require a build. Please remove private paths and machine details from issue reports. Never attach pairing files, keys or system snapshots.

[MIT license](LICENSE) · The binary bundle includes the Mbed TLS license.
