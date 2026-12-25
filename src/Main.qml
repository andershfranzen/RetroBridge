import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 730
    height: 700
    minimumWidth: 560
    minimumHeight: 610
    visible: true
    title: "RetroBridge"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool online: !!backend.status.online
    readonly property var backup: backend.status.backup || ({})
    readonly property var transfer: backend.status.progress || ({})
    readonly property bool idle: backend.operation === ""
    component Note: Label {
        color: win.soft
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        Layout.fillWidth: true
    }
    readonly property bool isolated: backend.state === "private" || backend.state === "starting"
    readonly property bool live: backend.state === "active" || backend.state === "private"
    readonly property bool ready: backend.state === "ready"
    readonly property bool checking: backend.state === "checking"
    readonly property color soft: Qt.alpha(theme.foreground,0.70)
    readonly property color line: Qt.alpha(theme.foreground,0.21)
    readonly property string action: backend.state === "active" ? qsTr("Connected") : live ? qsTr("Show desktop") : ready ? qsTr("Connect") : qsTr("Check again")
    readonly property string statusText: ({
        private: qsTr("Private XP session running"),
        starting: qsTr("Connecting to the private XP session…"),
        active: qsTr("Remote Desktop is open"),
        ready: qsTr("Ready to sign in"),
        pending: qsTr("Finish sign-in in the Remote Desktop window."),
        checking: qsTr("Checking connection…"),
        route: qsTr("Check your LAN route and Linux address."),
        folder: qsTr("Cannot open the transfer folder."),
        offline: qsTr("Open the XP connector and check the LAN."),
        tools: qsTr("Desktop requires FreeRDP 3, Zenity and iproute2.")
    })[backend.state] || qsTr("Connection check failed.")
    function primary() { if (!checking && !help.visible && !confirm.visible) backend.refresh(live || ready) }
    onActiveChanged: if (active) backend.refresh(false)
    Component.onCompleted: {
        backend.refresh(false)
        if (Qt.application.arguments.indexOf("--agents") >= 0)
            Qt.callLater(function() { agents.open() })
    }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "1"; onActivated: tabs.currentIndex=0 }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "2"; onActivated: tabs.currentIndex=1 }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "3"; onActivated: tabs.currentIndex=2 }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "4"; onActivated: tabs.currentIndex=3 }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "Q"; onActivated: win.close() }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "Space"; onActivated: win.primary() }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "F"; onActivated: backend.showFolder() }
    Shortcut { enabled: !win.onboarding && !agents.visible; sequence: "R"; onActivated: backend.refresh(false) }

    component ActionButton: Button {
        id: control
        property bool primary: false
        Material.roundedScale: theme.radius
        leftPadding: 18
        rightPadding: 18
        implicitHeight: 42
        opacity: enabled ? 1 : 0.48
        background: Rectangle {
            radius: theme.radius
            border.color: control.visualFocus ? theme.foreground : win.line
            color: control.primary ? theme.accent : Qt.alpha(theme.foreground,control.hovered ? 0.13 : 0.04)
            opacity: control.down ? 0.68 : 1
        }
        contentItem: Label {
            text: control.text
            color: control.primary ? theme.accentForeground : theme.foreground
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
    Agents { id: agents }
    readonly property bool paired: !!backend.profile.host
    property bool instructions: false
    readonly property bool onboarding: !paired || instructions
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(530, win.width-72)
        spacing: 15
        visible: win.onboarding
        RowLayout {
            spacing: 18
            Image { source: "qrc:/retrobridge.svg"; sourceSize.width: 64; sourceSize.height: 64 }
            ColumnLayout {
                spacing: 3
                Label { text: "RETROBRIDGE   /   COMMUNITY"; color: theme.accent; font.bold: true; font.letterSpacing: 1.4 }
                Label { text: win.paired ? qsTr("Finish on Windows XP") : qsTr("Pair a Windows XP PC"); font.pixelSize: 26; font.bold: true }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.line }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !win.paired
            spacing: 12
            Note { text: qsTr("Connect both PCs to the same trusted LAN. On XP, open Command Prompt and run ipconfig and hostname.") }
            GridLayout {
                columns: 2; columnSpacing: 20; rowSpacing: 8
                Layout.fillWidth: true
                Label { text: qsTr("XP computer name") }
                TextField { id: pc; objectName: "xpName"; Layout.fillWidth: true; placeholderText: "GAMEPC"; maximumLength: 15 }
                Label { text: qsTr("XP IPv4 address") }
                TextField { id: host; objectName: "xpAddress"; Layout.fillWidth: true; placeholderText: "192.168.0.40"; maximumLength: 15 }
                Label { text: qsTr("Windows username") }
                TextField { id: user; objectName: "xpUser"; Layout.fillWidth: true; placeholderText: qsTr("Local account"); maximumLength: 20 }
                Label { text: qsTr("Wake-on-LAN MAC") }
                TextField { id: mac; Layout.fillWidth: true; placeholderText: qsTr("Optional"); maximumLength: 17 }
            }
            Note { text: qsTr("Linux detects its own address. Reserve both addresses on your router. No Windows password is needed for file transfers.") }
            Note { text: qsTr("The setup folder contains a private pairing key. Copy it using a trusted USB drive and keep it out of shared folders.") }
            ActionButton {
                primary: true
                Layout.alignment: Qt.AlignRight
                objectName: "createKit"
                enabled: win.idle && pc.text.trim().length > 0 && host.text.trim().length > 0 && user.text.trim().length > 0
                text: win.idle ? qsTr("Create XP setup folder") : qsTr("Creating…")
                onClicked: { win.instructions=true; backend.pair(pc.text,host.text,user.text,mac.text) }
            }
        }
        ColumnLayout {
            visible: win.paired
            spacing: 18
            Layout.fillWidth: true
            Label { text: (backend.profile.source || "") + "   →   " + (backend.profile.host || ""); font.family: "monospace"; font.pixelSize: 17 }
            Note { text: qsTr("1. Copy the entire XP Setup folder to a trusted USB drive. Keep RetroBridge.exe and RetroBridge.pair together.") }
            Note { text: qsTr("2. On XP, run RetroBridge.exe and confirm the two addresses. Allow TCP 42672 only from the Linux address if the firewall asks.") }
            Note { text: qsTr("3. When the connector is online, delete the setup copies from the drive and Linux. You can recreate them from Settings.") }
            Label { text: win.online ? qsTr("XP connector online") : qsTr("Waiting for the XP connector…"); color: theme.accent; font.bold: true }
            Note { visible: text.length > 0; text: backend.status.error || (backend.result === "verify" ? qsTr("Pairing verified") : backend.result === "failed" ? qsTr("Check Wi-Fi, XP sign-in and the firewall exception.") : "") }
            RowLayout {
                ActionButton { text: qsTr("Open setup folder"); enabled: win.idle; onClicked: backend.exportKit() }
                ActionButton { text: qsTr("Test link"); enabled: win.idle; onClicked: backend.act("verify") }
                Item { Layout.fillWidth: true }
                ActionButton { primary: true; text: qsTr("Open dashboard"); onClicked: win.instructions=false }
            }
        }
        ToolButton { text: "Agent access  ·  MCP"; Layout.alignment: Qt.AlignHCenter; onClicked: agents.open() }
        Note { text: backend.setupError; visible: text.length>0; color: theme.accent }
    }
    ColumnLayout {
        visible: !win.onboarding
        anchors.centerIn: parent
        width: Math.min(780,win.width-64)
        height: Math.min(660,win.height-52)
        spacing: 15
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        RowLayout {
            spacing: 16
            Image { source: "qrc:/retrobridge.svg"; sourceSize.width: 76; sourceSize.height: 76 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Label { Layout.fillWidth: true; elide: Text.ElideRight; text: backend.profile.name || "Windows XP"; font.pixelSize: 24; font.bold: true }
                Label { text: "Windows XP"; color: win.soft }
                Label { text: backend.profile.host || ""; font.family: "monospace"; color: win.soft }
            }
            ActionButton {
                objectName: "connectButton"
                primary: true
                text: win.action
                enabled: !win.checking && backend.state !== "active"
                onClicked: win.primary()
            }
        }
        RowLayout {
            spacing: 10
            Rectangle { implicitWidth: 9; implicitHeight: 9; radius: 5; color: win.online ? (theme.light ? "#218052" : "#86d69d") : theme.accent }
            Label { text: (win.online ? qsTr("XP connector online") : qsTr("XP connector offline"))+"   ·   "+win.statusText; Layout.fillWidth: true; wrapMode: Text.Wrap }
            ToolButton { text: qsTr("Refresh"); onClicked: backend.refresh(false); Material.roundedScale: theme.radius }
        }
        TabBar {
            id: tabs
            objectName: "tabs"
            Layout.fillWidth: true
            Material.roundedScale: theme.radius
            background: Rectangle { color: Qt.alpha(theme.foreground,0.055) }
            Repeater {
                model: [qsTr("Files"),qsTr("Games"),qsTr("Backups"),qsTr("Settings")]
                TabButton {
                    required property string modelData
                    text: modelData
                    font.bold: checked
                    Material.roundedScale: theme.radius
                }
            }
        }
        StackLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            currentIndex: tabs.currentIndex
            ColumnLayout {
                spacing: 12
                RowLayout {
                    Label { text: qsTr("Transfer queue"); Layout.fillWidth: true; font.bold: true; font.pixelSize: 18 }
                    ActionButton { text: backend.status.error ? qsTr("Retry now") : qsTr("Sync now"); enabled: win.idle; onClicked: backend.act("sync") }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: theme.radius
                    border.color: drop.containsDrag ? theme.accent : win.line
                    color: Qt.alpha(theme.foreground,drop.containsDrag ? 0.14 : 0.045)
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 8
                        Label {
                            text: backend.busy ? qsTr("Copying…") : backend.failed ? qsTr("Some files were skipped. Check names and permissions.") : qsTr("Drop files here to send to XP")
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            font.bold: true
                        }
                        ProgressBar { Layout.fillWidth: true; visible: !!win.transfer.size; value: visible ? win.transfer.done / win.transfer.size : 0 }
                        Label { Layout.fillWidth: true; visible: !!win.transfer.size; elide: Text.ElideRight; textFormat: Text.PlainText; text: visible ? (win.transfer.incoming ? "↓ " : "↑ ") + Math.floor(100 * win.transfer.done / win.transfer.size) + "%  ·  " + win.transfer.rate + " MiB/s  ·  " + win.transfer.name : "" }
                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            model: backend.files
                            ScrollBar.vertical: ScrollBar {}
                            delegate: Label {
                                required property string modelData
                                width: ListView.view.width - 14
                                height: 28
                                textFormat: Text.PlainText
                                elide: Text.ElideMiddle
                                text: modelData
                                color: win.soft
                            }
                            Label { visible: backend.files.length === 0; text: qsTr("No transfers yet"); color: win.soft }
                        }
                    }
                    DropArea {
                        id: drop
                        anchors.fill: parent
                        enabled: !backend.busy
                        keys: ["text/uri-list"]
                        onEntered: drag => { drag.accepted = drag.hasUrls && (drag.supportedActions & Qt.CopyAction) !== 0 }
                        onDropped: dropEvent => {
                            if (dropEvent.hasUrls && (dropEvent.supportedActions & Qt.CopyAction)) {
                                backend.stage(dropEvent.urls)
                                dropEvent.accept(Qt.CopyAction)
                            }
                        }
                    }
                }
                RowLayout {
                    spacing: 10
                    ActionButton { text: qsTr("…  To XP"); Layout.fillWidth: true; onClicked: backend.browse("out") }
                    ActionButton { text: qsTr("↓  From XP"); Layout.fillWidth: true; onClicked: backend.browse("in") }
                    ActionButton { text: qsTr("↑  Sent"); Layout.fillWidth: true; onClicked: backend.browse("sent") }
                }
                Note { text: qsTr("On XP, right-click a file and choose Send To → RetroBridge.") }
            }
            ColumnLayout {
                Note { text: qsTr("Choose custom games in Games on XP. Some need a physical display.") }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: backend.status.games || []
                    clip: true
                    spacing: 1
                    ScrollBar.vertical: ScrollBar {}
                    delegate: RowLayout {
                        required property var modelData
                        width: ListView.view.width - 16
                        Label { textFormat: Text.PlainText; text: modelData.title; Layout.fillWidth: true; elide: Text.ElideRight }
                        ActionButton { implicitHeight: 36; text: qsTr("Play"); enabled: win.online && win.idle; onClicked: backend.act("game-"+modelData.id) }
                    }
                    Label { visible: !backend.status.games?.length; text: qsTr("Waiting for the XP library") }
                }
            }
            ColumnLayout {
                spacing: 12
                Label { text: qsTr("Save history"); font.bold: true; font.pixelSize: 19 }
                Note { text: qsTr("Every 30 minutes, changed saves and profiles are copied to dated folders on Linux.") }
                Note { text: win.backup.time ? qsTr("Last check: %1").arg(new Date(win.backup.time*1000).toLocaleString(Qt.locale(),Locale.ShortFormat)) : qsTr("No backup yet") }
                Note { text: win.backup.time ? qsTr("%1 files tracked across %2 folders").arg(win.backup.files).arg(win.backup.roots) : "" }
                Note { text: "Choose up to four more folders in Save backups on XP." }
                Item { Layout.fillHeight: true }
                RowLayout {
                    ActionButton { text: qsTr("Back up now"); enabled: win.online && win.idle; onClicked: backend.act("backup") }
                    ActionButton { text: qsTr("Open backups"); onClicked: backend.browse("backup") }
                }
            }
            ScrollView {
                id: settingsScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 0
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    width: settingsScroll.availableWidth - 10
                    spacing: 10
                    RowLayout {
                        Note { text: qsTr("Separate pointer, no clipboard. Close the viewer to stay connected.") }
                        ActionButton {
                            text: win.isolated ? qsTr("Disconnect private session") : qsTr("Start private session")
                            enabled: win.idle && (win.isolated || (win.ready && backend.status.remember && win.online))
                            onClicked: backend.act(win.isolated ? "private-stop" : "private-start")
                        }
                    }
                    RowLayout {
                        Note { text: qsTr("Linux keyring") + " · " + (backend.profile.account || "") }
                        ActionButton { text: backend.status.remember ? qsTr("Forget password") : qsTr("Save password"); enabled: win.idle; onClicked: backend.act(backend.status.remember?"forget":"remember") }
                    }
                    RowLayout {
                        Note { text: qsTr("Share text on a standard login. File pasting stays off.") }
                        ActionButton { text: backend.status.clipboard ? qsTr("Disable sharing") : qsTr("Enable sharing"); enabled: win.idle; onClicked: backend.act("clipboard") }
                    }
                    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.line }
                    RowLayout {
                        Note { text: qsTr("Linux address") + "   " + (backend.profile.source || "") }
                        ActionButton { text: qsTr("XP setup"); onClicked: win.instructions=true }
                    }
                    RowLayout {
                        ActionButton { text: qsTr("Start tray at login"); enabled: win.idle; onClicked: backend.act("tray-on") }
                        ActionButton { text: qsTr("Disable tray"); enabled: win.idle; onClicked: backend.act("tray-off") }
                        ActionButton { text: qsTr("Check updates"); enabled: win.idle; onClicked: backend.act("updates") }
                    }
                    Note { text: qsTr("Power controls affect the XP computer. Wake requires hardware support.") }
                    RowLayout {
                        ActionButton { text: qsTr("Wake"); enabled: win.idle && !!backend.profile.mac; onClicked: backend.act("wake") }
                        ActionButton { text: qsTr("Restart"); enabled: win.online && win.idle; onClicked: { confirm.restart=true; confirm.open() } }
                        ActionButton { text: qsTr("Shut down"); enabled: win.online && win.idle; onClicked: { confirm.restart=false; confirm.open() } }
                    }
                }
            }
        }
        Note {
            visible: text.length>0
            maximumLineCount: 2
            elide: Text.ElideRight
            text: !win.idle ? qsTr("Working…") :
                backend.result.startsWith("No newer") || backend.result.includes("available.") ? backend.result :
                backend.result === "tray-on" ? qsTr("Tray enabled") : backend.result === "tray-off" ? qsTr("Tray disabled") : backend.result==="failed" ? qsTr("Action failed. Check the connection and try again.") :
                backend.result==="restart" || backend.result==="shutdown" ? qsTr("Power request sent. Run shutdown -a on XP within 60 seconds to cancel.") :
                backend.status.error ? String(backend.status.error) : backend.result==="wake" ? qsTr("Wake packet sent") :
                backend.result.startsWith("game-") ? qsTr("Game launch requested") : backend.result==="sync" || backend.result==="backup" ? qsTr("Sync complete") : ""
        }
        RowLayout {
            ToolButton { text: "Agent access  ·  MCP"; onClicked: agents.open() }
            Item { Layout.fillWidth: true }
            ToolButton { text: qsTr("Shortcuts") + "  ?"; onClicked: help.open(); Material.roundedScale: theme.radius }
        }
    }
    Dialog {
        id: confirm
        property bool restart: false
        modal: true
        focus: true
        anchors.centerIn: Overlay.overlay
        width: Math.min(440,win.width-50)
        title: restart ? qsTr("Restart Windows XP?") : qsTr("Shut down Windows XP?")
        background: Rectangle { radius: theme.radius; color: theme.background; border.color: win.line }
        contentItem: Label { wrapMode: Text.Wrap; text: qsTr("Save your work. Windows will wait 60 seconds and close the remote session.") }
        standardButtons: Dialog.Yes | Dialog.Cancel
        onAccepted: backend.act(restart ? "restart" : "shutdown")
    }
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space", action: win.action },
                    { keys: "F", action: qsTr("Open folder") },
                    { keys: "R", action: qsTr("Refresh") },
                    { keys: "1 – 4", action: qsTr("Switch tabs") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 64
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
