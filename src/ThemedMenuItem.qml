import QtQuick
import QtQuick.Controls

// A menu row in the app's own palette. Material's default menu surface is too
// close to the sidebar to read, so the menu draws its own background and the
// rows stay quiet until the pointer or the keyboard reaches them.
MenuItem {
    id: control

    implicitHeight: 32
    leftPadding: 12
    rightPadding: 12

    contentItem: Label {
        text: control.text
        color: control.enabled ? theme.text : theme.faint
        font.pixelSize: 13
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: control.down ? theme.hover : control.hovered ? theme.hover : "transparent"
    }
}
