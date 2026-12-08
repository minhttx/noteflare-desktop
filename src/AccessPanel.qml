import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The first screen, and the lock screen. The token opens the door to the
// server; the passphrase opens the notes, and only this machine sees it.
Rectangle {
    id: root
    color: theme.background

    signal keepEditingOffline()

    readonly property bool setup: backend.state === "setup"
    readonly property bool connecting: backend.state === "connecting"
    readonly property bool locked: backend.state === "locked"
    readonly property bool reconnecting: backend.state === "reconnect"
    readonly property bool needsPassphrase: locked || reconnecting
    // A rejected token is not a passphrase problem: the same screen asks for
    // a fresh API token while the decrypted draft stays in memory.
    readonly property bool tokenMode: reconnecting && backend.tokenRejected
    readonly property bool textFocus: urlField.activeFocus || tokenField.activeFocus
        || passField.activeFocus || codeField.activeFocus
    property bool recovery: false
    property bool showToken: false

    function submit() {
        if (root.setup)
            backend.connectServer(urlField.text, tokenField.text)
        else if (root.reconnecting) {
            if (root.tokenMode)
                backend.reconnectWithToken(tokenReconnectField.text)
            else if (root.recovery)
                backend.reconnectWithRecoveryCode(codeField.text)
            else
                backend.reconnect(passField.text)
        } else if (root.locked)
            root.recovery ? backend.unlockWithRecoveryCode(codeField.text)
                          : backend.unlock(passField.text)
    }
    function focusCurrent() {
        if (root.setup)
            urlField.forceActiveFocus()
        else if (root.tokenMode)
            tokenReconnectField.forceActiveFocus()
        else if (root.needsPassphrase)
            (root.recovery ? codeField : passField).forceActiveFocus()
    }

    Component.onCompleted: focusCurrent()
    Connections {
        target: backend
        function onStateChanged() {
            root.recovery = false
            Qt.callLater(root.focusCurrent)
        }
        function onTokenRejectedChanged() {
            Qt.callLater(root.focusCurrent)
        }
        function onErrorChanged() {
            if (root.tokenMode)
                tokenReconnectField.selectAll()
            else if (root.needsPassphrase && backend.error !== "")
                passField.selectAll()
        }
    }

    Rectangle {
        id: card
        width: Math.min(parent.width - 64, 430)
        height: column.implicitHeight + 56
        anchors.centerIn: parent
        radius: theme.radius
        color: theme.panel
        border.width: 1
        border.color: theme.border

        ColumnLayout {
            id: column
            anchors.fill: parent
            anchors.margins: 28
            spacing: 12

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                width: 26
                height: 3
                radius: 1.5
                color: theme.accent
            }

            Label {
                Layout.fillWidth: true
                text: root.setup ? qsTr("NoteFlare")
                    : root.tokenMode ? qsTr("Reconnect with a new token")
                    : root.reconnecting ? qsTr("Reconnect to save your draft")
                                        : qsTr("Unlock your notes")
                color: theme.text
                font.pixelSize: 26
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                visible: root.reconnecting && !root.tokenMode
                text: qsTr("Your unsaved note is still here. Enter your passphrase to reconnect and save it.")
                color: theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                visible: root.tokenMode
                text: qsTr("The server rejected this app's token. Paste a new one from NoteFlare → Account → Integrations. Your draft is still here.")
                color: theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                visible: root.setup
                text: qsTr("Connect to your NoteFlare server. Notes are encrypted on this machine before they are sent.")
                color: theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                visible: root.needsPassphrase
                text: backend.account
                color: theme.accent
                font.pixelSize: 13
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.error !== ""
                Layout.preferredHeight: errorText.implicitHeight + 20
                radius: Math.min(4, theme.radius)
                color: theme.dangerBackground
                border.width: 1
                border.color: theme.mix(theme.dangerBackground, theme.danger, 0.55)

                Label {
                    id: errorText
                    anchors.centerIn: parent
                    width: parent.width - 24
                    text: backend.error
                    color: theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: root.connecting || (backend.busy && (root.setup || root.needsPassphrase))
                spacing: 10
                Item { Layout.fillWidth: true }
                BusyIndicator {
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    running: true
                }
                Label {
                    text: root.connecting ? qsTr("Connecting…")
                        : root.recovery ? qsTr("Checking the recovery code…")
                        : root.reconnecting ? qsTr("Reconnecting…")
                                            : qsTr("Unlocking…")
                    color: theme.muted
                    font.pixelSize: 12
                }
                Item { Layout.fillWidth: true }
            }

            TextField {
                id: urlField
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                visible: root.setup && !root.connecting
                text: backend.server
                placeholderText: ""
                color: theme.text
                font.pixelSize: 13
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                leftPadding: 12
                rightPadding: 12
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: root.submit()
                background: Rectangle {
                    color: theme.background
                    radius: Math.min(4, theme.radius)
                    border.width: urlField.activeFocus ? 2 : 1
                    border.color: urlField.activeFocus ? theme.accent : theme.border
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("https://notes.example.com")
                        color: theme.faint
                        font.pixelSize: 13
                        visible: urlField.text.length === 0
                    }
                }
            }

            TextField {
                id: tokenField
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                visible: root.setup && !root.connecting
                text: backend.token
                echoMode: root.showToken ? TextInput.Normal : TextInput.Password
                placeholderText: ""
                color: theme.text
                font.pixelSize: 13
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                leftPadding: 12
                rightPadding: 12
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: root.submit()
                background: Rectangle {
                    color: theme.background
                    radius: Math.min(4, theme.radius)
                    border.width: tokenField.activeFocus ? 2 : 1
                    border.color: tokenField.activeFocus ? theme.accent : theme.border
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("API token (nf_…)")
                        color: theme.faint
                        font.pixelSize: 13
                        visible: tokenField.text.length === 0
                    }
                }
            }

            CheckBox {
                Layout.fillWidth: true
                visible: root.setup && !root.connecting
                text: qsTr("Show token")
                checked: root.showToken
                onToggled: root.showToken = checked
                font.pixelSize: 12
            }

            TextField {
                id: passField
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                visible: root.needsPassphrase && !root.recovery && !backend.busy
                    && !root.tokenMode
                echoMode: TextInput.Password
                placeholderText: ""
                color: theme.text
                font.pixelSize: 13
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                leftPadding: 12
                rightPadding: 12
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: root.submit()
                background: Rectangle {
                    color: theme.background
                    radius: Math.min(4, theme.radius)
                    border.width: passField.activeFocus ? 2 : 1
                    border.color: passField.activeFocus ? theme.accent : theme.border
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Passphrase")
                        color: theme.faint
                        font.pixelSize: 13
                        visible: passField.text.length === 0
                    }
                }
            }

            TextField {
                id: codeField
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                visible: root.needsPassphrase && root.recovery && !backend.busy
                    && !root.tokenMode
                placeholderText: ""
                color: theme.text
                font.pixelSize: 13
                font.family: "monospace"
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                leftPadding: 12
                rightPadding: 12
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: root.submit()
                background: Rectangle {
                    color: theme.background
                    radius: Math.min(4, theme.radius)
                    border.width: codeField.activeFocus ? 2 : 1
                    border.color: codeField.activeFocus ? theme.accent : theme.border
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Recovery code")
                        color: theme.faint
                        font.pixelSize: 13
                        visible: codeField.text.length === 0
                    }
                }
            }

            TextField {
                id: tokenReconnectField
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                visible: root.tokenMode && !backend.busy
                placeholderText: ""
                echoMode: TextInput.Password
                color: theme.text
                font.pixelSize: 13
                font.family: "monospace"
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                leftPadding: 12
                rightPadding: 12
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: root.submit()
                background: Rectangle {
                    color: theme.background
                    radius: Math.min(4, theme.radius)
                    border.width: tokenReconnectField.activeFocus ? 2 : 1
                    border.color: tokenReconnectField.activeFocus ? theme.accent : theme.border
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("New API token (nf_…)")
                        color: theme.faint
                        font.pixelSize: 13
                        visible: tokenReconnectField.text.length === 0
                    }
                }
            }

            CheckBox {
                Layout.fillWidth: true
                visible: root.needsPassphrase && !root.tokenMode
                text: qsTr("Use a recovery code")
                checked: root.recovery
                onToggled: {
                    root.recovery = checked
                    Qt.callLater(root.focusCurrent)
                }
                font.pixelSize: 12
            }

            Button {
                id: submitButton
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                visible: (root.setup || root.needsPassphrase) && !root.connecting && !backend.busy
                enabled: !backend.busy
                text: root.setup ? qsTr("Connect")
                    : root.tokenMode ? qsTr("Reconnect with this token")
                    : root.reconnecting ? (root.recovery ? qsTr("Reconnect with recovery code")
                                                         : qsTr("Reconnect and save"))
                    : root.recovery ? qsTr("Unlock with recovery code") : qsTr("Unlock")
                onClicked: root.submit()
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                contentItem: Label {
                    text: submitButton.text
                    color: theme.accentForeground
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: Qt.darker(theme.accent, submitButton.down ? 1.2
                        : submitButton.hovered ? 1.08 : 1)
                }
            }

            Button {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                visible: root.reconnecting && !backend.busy
                flat: true
                text: qsTr("Keep editing offline")
                onClicked: root.keepEditingOffline()
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                contentItem: Label {
                    text: parent.text
                    color: theme.muted
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: parent.hovered ? theme.hover : "transparent"
                }
            }

            Label {
                Layout.fillWidth: true
                visible: root.setup
                text: qsTr("The token lets this app reach the server. Your passphrase is only used here, to decrypt notes.")
                color: theme.faint
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Button {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                visible: root.locked
                flat: true
                text: qsTr("Change server")
                onClicked: backend.changeServer()
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                contentItem: Label {
                    text: parent.text
                    color: theme.muted
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: parent.hovered ? theme.hover : "transparent"
                }
            }
        }
    }
}
