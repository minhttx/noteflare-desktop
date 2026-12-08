import QtQuick
import QtQuick.Controls

// What "Share link" produced: the new URL, or the reason the server refused
// it. Stock NoteFlare only lets the web app create links, so the refusal path
// points there instead of inventing a link the server never stored.
Rectangle {
    id: root
    anchors.fill: parent
    color: "#cc000000"
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    property bool unavailable: false
    property string url: ""
    property string reason: ""
    signal dismissed()

    function copy() {
        linkField.selectAll()
        linkField.copy()
    }

    onVisibleChanged: if (visible && !unavailable)
        Qt.callLater(function() {
            linkField.forceActiveFocus()
            linkField.selectAll()
        })

    MouseArea {
        anchors.fill: parent
        onClicked: root.dismissed()
    }

    DialogPanel {
        anchors.centerIn: parent
        width: Math.min(root.width - 80, 540)
        height: column.height + 48

        // Clicks on the panel stay on it.
        MouseArea { anchors.fill: parent }

        Column {
            id: column
            anchors.centerIn: parent
            width: parent.width - 64
            spacing: 9

            Label {
                text: qsTr("Share link")
                color: theme.text
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Label {
                width: parent.width
                text: root.unavailable
                    ? qsTr("Shared links are created in the NoteFlare web app, and this token can't make one. Open the web app and use Share there.")
                    : qsTr("Anyone with this link can read a copy of this note. It stops working in 7 days.")
                color: theme.muted
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            Label {
                width: parent.width
                visible: root.unavailable && root.reason !== ""
                text: root.reason
                color: theme.faint
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            TextField {
                id: linkField
                width: parent.width
                visible: !root.unavailable
                readOnly: true
                selectByMouse: true
                text: root.url
                color: theme.text
                font.pixelSize: 12
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                background: Rectangle {
                    color: theme.background
                    radius: Math.min(4, theme.radius)
                    border.width: 1
                    border.color: theme.border
                }
            }

            Row {
                anchors.right: parent.right
                spacing: 10

                DialogButton {
                    visible: !root.unavailable
                    text: qsTr("Copy")
                    mnemonic: "C"
                    primary: true
                    onClicked: root.copy()
                }
                DialogButton {
                    visible: root.unavailable
                    text: qsTr("Open web app")
                    mnemonic: "O"
                    primary: true
                    onClicked: {
                        Qt.openUrlExternally(backend.server)
                        root.dismissed()
                    }
                }
                DialogButton {
                    text: qsTr("Close")
                    mnemonic: "X"
                    onClicked: root.dismissed()
                }
            }
        }
    }
}