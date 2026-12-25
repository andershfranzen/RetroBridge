import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: dialog
    title: "Agent access  /  MCP"
    modal: true
    background: Rectangle { color: theme.background; radius: 16; border.color: Qt.alpha(theme.foreground,0.22) }
    anchors.centerIn: Overlay.overlay
    width: Math.min(672, parent.width - 22)
    height: Math.min(662, parent.height - 22)
    standardButtons: Dialog.Close
    closePolicy: Popup.CloseOnEscape
    property bool useClassic: false
    onOpened: {
        useClassic = mcp.classicAvailable && !backend.profile.host
        target.currentIndex = useClassic ? 1 : 0
        pages.currentIndex=0
        connectClient()
    }
    function connectClient() {
        mcp.open(useClassic)
        operations.checked=!!mcp.grants.operations
        screenAccess.checked=!!mcp.grants.screen
        inputAccess.checked=!!mcp.grants.input
        powerAccess.checked=!!mcp.grants.power
        developer.checked=!!mcp.grants.developer
    }
    onClosed: mcp.close()
    component Detail: Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Qt.alpha(theme.foreground,0.78)
    }
    contentItem: ColumnLayout {
        spacing: 8
        RowLayout {
            Label { text: "Connection"; font.bold: true }
            ComboBox {
                id: target
                model: mcp.classicAvailable ? ["Community","Existing installation"] : ["Community"]
                Layout.preferredWidth: 232
                onActivated: { dialog.useClassic=currentIndex===1; dialog.connectClient() }
            }
            Item { Layout.fillWidth: true }
            Label { text: mcp.items.length ? "●  Connected" : mcp.waiting ? "Connecting…" : "Offline"; color: theme.accent }
        }
        TabBar {
            id: pages
            Layout.fillWidth: true
            TabButton { text: "Connect an agent" }
            TabButton { text: "Permissions" }
            TabButton { text: "Tool console" }
        }
        StackLayout {
            currentIndex: pages.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                spacing: 12
                Detail { text: "Paste this local stdio configuration into your agent’s MCP settings. Restart the agent to load its tools. No network listener or pairing key is shared." }
                TextArea {
                    text: mcp.config
                    readOnly: true
                    selectByMouse: true
                    font.family: "monospace"
                    font.pixelSize: 13
                    wrapMode: TextEdit.WrapAnywhere
                    Layout.fillWidth: true
                    background: Rectangle { radius: 8; color: Qt.alpha(theme.foreground,0.055) }
                }
                RowLayout {
                    Button { text: "Copy configuration"; onClicked: { mcp.copyConfig(); copied.restart() } }
                    Label { text: "Copied"; visible: copied.running; color: theme.accent }
                    Timer { id: copied; interval: 1700 }
                }
                Detail { text: "Read-only by default. Agents can see status, game titles and queue filenames. Use Permissions to allow more." }
                Item { Layout.fillHeight: true }
            }
            ColumnLayout {
                spacing: 1
                Detail { text: "All local MCP clients for this pair keep the selected permissions across restarts until you revoke them." }
                CheckBox { id: operations; text: "Sync files, back up saves, open games and wake XP" }
                CheckBox { id: screenAccess; text: "View XP screenshots, tasks, services and system settings" }
                CheckBox { id: inputAccess; text: "Control private desktop and request system tools with Operations" }
                CheckBox { id: powerAccess; text: "Request restart or shutdown with local confirmation" }
                CheckBox { id: developer; text: "Developer mode · edit shared documents and request XP changes" }
                Detail { text: "Screen exposes private data. Input can interact with approval dialogs. Developer mode permits document edits without prompts." }
                RowLayout {
                    Button {
                        text: "Allow until revoked"
                        enabled: operations.checked || screenAccess.checked || inputAccess.checked || powerAccess.checked || developer.checked
                        onClicked: mcp.allow(operations.checked,screenAccess.checked,inputAccess.checked,powerAccess.checked,developer.checked)
                    }
                    Button {
                        text: "Revoke all"
                        onClicked: {
                            mcp.allow(false,false,false,false,false)
                            operations.checked=screenAccess.checked=inputAccess.checked=powerAccess.checked=developer.checked=false
                        }
                    }
                }
                Detail {
                    property var active: ["operations","screen","input","power","developer"].filter(k=>mcp.grants[k])
                    text: !active.length ? "Read-only access" : (mcp.grants.persistent ? "Until revoked" : "Legacy access until " + new Date(mcp.grants.until*1000).toLocaleTimeString(Qt.locale(),Locale.ShortFormat)) + " · " + active.join(", ")
                }
                Item { Layout.fillHeight: true }
            }
            ColumnLayout {
                spacing: 6
                property var selected: mcp.items[tools.currentIndex] || ({})
                RowLayout {
                    ComboBox {
                        id: tools
                        model: mcp.items
                        textRole: "name"
                        Layout.fillWidth: true
                        onActivated: args.text="{}"
                    }
                    Button { text: "Run"; enabled: !mcp.waiting && tools.currentIndex>=0; onClicked: mcp.call(tools.currentIndex,args.text) }
                }
                Detail { text: (parent.selected.kind || "") + "  ·  " + (parent.selected.description || "") }
                Detail { text: JSON.stringify(parent.selected.schema?.properties || {}); font.family: "monospace"; font.pixelSize: 11; maximumLineCount: 4; elide: Text.ElideRight }
                TextField { id: args; text: "{}"; placeholderText: "JSON arguments"; font.family: "monospace"; Layout.fillWidth: true; maximumLength: 4096 }
                ScrollView {
                    visible: mcp.picture.length===0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    TextArea { text: mcp.message; textFormat: TextEdit.PlainText; readOnly: true; selectByMouse: true; font.family: "monospace"; wrapMode: TextEdit.WrapAnywhere }
                }
                Image { visible: mcp.picture.length>0; source: mcp.picture; cache: false; fillMode: Image.PreserveAspectFit; Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 0; Layout.minimumWidth: 0 }
            }
        }
        Detail { visible: pages.currentIndex!==2 && (!mcp.items.length || mcp.message.indexOf("Could not")===0); text: mcp.message }
    }
}
