import QtQuick
import QtQuick.Controls

// Starting a note is one action, so the button is just a plus. The label lives
// in the tooltip and in the shortcut list, keeping the header quiet.
Button {
    id: root
    property int diameter: 36

    objectName: "newNoteButton"
    implicitWidth: diameter
    implicitHeight: diameter
    // Material's Button binds its own paddings, so `padding: 0` leaves the
    // content item squeezed to one side; set every edge instead.
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    // Material reserves 6 px top and bottom for its elevation shadow; without
    // this the plus would sit in a short, wide rectangle instead of a square.
    leftInset: 0
    rightInset: 0
    topInset: 0
    bottomInset: 0
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    HoverHandler { cursorShape: Qt.PointingHandCursor }
    ToolTip.visible: hovered
    ToolTip.delay: 400
    ToolTip.text: qsTr("New note")

    contentItem: Item {
        AppIcon {
            anchors.centerIn: parent
            name: "plus"
            width: Math.round(root.diameter * 0.44)
            height: width
            color: root.enabled ? theme.accentForeground : theme.faint
        }
    }
    background: Rectangle {
        radius: Math.min(6, theme.radius + 2)
        color: root.enabled
            ? Qt.darker(theme.accent, root.down ? 1.2 : root.hovered ? 1.08 : 1)
            : theme.raised
        border.width: root.enabled ? 0 : 1
        border.color: theme.border
    }
}
