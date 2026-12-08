import QtQuick
import QtQuick.Controls

// Every shortcut in one place, opened with ?.
Rectangle {
    id: root
    anchors.fill: parent
    color: "#cc000000"
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    signal dismissed()

    readonly property var shortcuts: [
        { keys: "Ctrl N", action: qsTr("New note") },
        { keys: "Ctrl S", action: qsTr("Save") },
        { keys: "Space", action: qsTr("Save when there are changes") },
        { keys: "Ctrl E", action: qsTr("Preview or edit the Markdown") },
        { keys: "Ctrl F", action: qsTr("Search notes") },
        { keys: "Ctrl R", action: qsTr("Sync now") },
        { keys: "Ctrl 1 / 2 / 3", action: qsTr("Notes, archive or trash") },
        { keys: "Ctrl P", action: qsTr("Pin or unpin") },
        { keys: "Ctrl B / I", action: qsTr("Bold or italic") },
        { keys: "Ctrl K", action: qsTr("Insert a link") },
        { keys: "Ctrl Shift A", action: qsTr("Archive or unarchive") },
        { keys: "Ctrl Shift T", action: qsTr("Trash or restore") },
        { keys: "Ctrl Delete", action: qsTr("Delete forever") },
        { keys: "Alt ↑ / ↓", action: qsTr("Previous or next note") },
        { keys: "Esc", action: qsTr("Close a dialog, the preview or the search") },
        { keys: "Q", action: qsTr("Quit") },
        { keys: "?", action: qsTr("Show these shortcuts") }
    ]

    MouseArea {
        anchors.fill: parent
        onClicked: root.dismissed()
    }

    DialogPanel {
        anchors.centerIn: parent
        width: Math.min(root.width - 64, 540)
        height: column.implicitHeight + 48

        MouseArea { anchors.fill: parent }

        Column {
            id: column
            anchors.centerIn: parent
            width: parent.width - 48
            spacing: 8

            Label {
                text: qsTr("Keyboard shortcuts")
                color: theme.text
                font.pixelSize: 17
                font.weight: Font.DemiBold
                bottomPadding: 6
            }

            Repeater {
                model: root.shortcuts
                delegate: Row {
                    required property var modelData
                    width: column.width
                    spacing: 14
                    Label {
                        width: 132
                        horizontalAlignment: Text.AlignRight
                        text: modelData.keys
                        color: theme.accent
                        font.pixelSize: 12
                        font.family: "monospace"
                    }
                    Label {
                        width: column.width - 146
                        text: modelData.action
                        color: theme.muted
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
