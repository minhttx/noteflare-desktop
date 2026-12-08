import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as Format

// One tile on the bento board. Its tint and edge carry the note's colour, the
// title and the first words carry the content, and the whole tile is the click
// target. Every tile is the same width; its height follows how much the note
// has to say, held inside a narrow band so short and tall tiles stay close.
Rectangle {
    id: root
    property var note: null
    property bool selected: false
    signal clicked()
    signal menuRequested()

    readonly property color tint: theme.noteColor(note ? note.color : "default")
    readonly property color surface: theme.mix(theme.background, tint,
                                               theme.light ? 0.16 : 0.18)
    readonly property color surfaceHover: theme.mix(theme.background, tint,
                                                    theme.light ? 0.26 : 0.28)

    readonly property int charsPerLine: Math.max(10, Math.floor((width - 34) / 6.6))
    readonly property int excerptLines: {
        const text = root.note ? root.note.excerpt : ""
        if (text.length === 0)
            return 0
        return Math.max(1, Math.min(3, Math.ceil(text.length / charsPerLine)))
    }

    // Lowest and tallest a tile may get. The range is deliberately tight: the
    // board should read as a grid, not as a wall of unrelated blocks.
    readonly property real minHeight: 120
    readonly property real maxHeight: 164

    implicitHeight: content.implicitHeight + 32
    height: Math.max(minHeight, Math.min(maxHeight, implicitHeight))
    clip: true
    radius: Math.min(8, Math.max(4, theme.radius * 2))
    color: hover.hovered ? surfaceHover : surface
    border.width: 1
    border.color: selected ? theme.accent
        : theme.mix(theme.background, tint, hover.hovered ? 0.62 : 0.40)

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 17
        anchors.rightMargin: 17
        anchors.topMargin: 15
        spacing: 7

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                width: 3
                height: 17
                radius: 1.5
                color: root.tint
                Layout.alignment: Qt.AlignTop
            }
            Label {
                Layout.fillWidth: true
                text: root.note && root.note.title !== "" ? root.note.title : qsTr("Untitled")
                color: theme.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
                // LayoutMirroring turns the start edge into the right in RTL.
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Rectangle {
                visible: root.note ? root.note.pinned : false
                width: 6
                height: 6
                radius: 3
                color: theme.accent
                Layout.alignment: Qt.AlignTop | Qt.AlignRight
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.note ? root.note.excerpt : ""
            color: theme.muted
            font.pixelSize: 12
            lineHeight: 1.15
            // LayoutMirroring turns the start edge into the right in RTL.
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.Wrap
            maximumLineCount: root.excerptLines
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
                    color: theme.mix(theme.background, root.tint,
                                     theme.light ? 0.24 : 0.26)
                    Text {
                        id: labelText
                        anchors.centerIn: parent
                        text: modelData
                        color: theme.text
                        font.pixelSize: 9
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }

        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.note && root.note.updatedAt
                ? Format.date(root.note.updatedAt, translator.language) : ""
            color: theme.faint
            font.pixelSize: 10
            // LayoutMirroring turns the start edge into the right in RTL.
            horizontalAlignment: Text.AlignLeft
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: root.clicked() }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: root.menuRequested()
    }
}
