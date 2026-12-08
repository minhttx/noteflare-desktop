import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One row in the note list: a colored edge, the title, the first real line of
// the body, and the labels. The whole row is the click target.
Item {
    id: root
    property var note: null
    property bool selected: false
    signal clicked()
    signal menuRequested()

    implicitHeight: content.implicitHeight + 22

    Rectangle {
        id: face
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        color: root.selected
            ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.15)
            : rowHover.hovered ? theme.hover : "transparent"
        border.width: root.selected ? 1 : 0
        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.4)
    }

    Rectangle {
        width: 3
        height: parent.height - 16
        anchors.left: parent.left
        anchors.leftMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        radius: 1.5
        color: theme.noteColor(root.note ? root.note.color : "default")
        opacity: root.selected ? 1 : 0.75
    }

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 15
        anchors.rightMargin: 12
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: root.note && root.note.title !== "" ? root.note.title : qsTr("Untitled")
                color: theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Rectangle {
                visible: root.note ? root.note.pinned : false
                width: 5
                height: 5
                radius: 2.5
                color: theme.accent
                Layout.alignment: Qt.AlignVCenter
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.note ? root.note.excerpt : ""
            color: theme.muted
            font.pixelSize: 12
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            visible: root.note && root.note.labels.length > 0

            Repeater {
                model: root.note ? root.note.labels.slice(0, 3) : []
                delegate: Rectangle {
                    required property string modelData
                    implicitWidth: labelText.implicitWidth + 12
                    implicitHeight: 16
                    radius: Math.min(4, theme.radius)
                    color: theme.raised
                    Text {
                        id: labelText
                        anchors.centerIn: parent
                        text: modelData
                        color: theme.muted
                        font.pixelSize: 9
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }
    }

    HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.clicked() }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: root.menuRequested()
    }
}
