import QtQuick
import QtQuick.Controls

// A compact, icon-only action button. The glyph is drawn by AppIcon, so it
// follows the palette and needs no image asset; the tooltip carries the label.
Button {
    id: root
    property string iconName: "edit"
    property string tip: ""
    property bool danger: false
    property bool primary: false
    property bool active: false
    property bool mirrorIcon: false
    property int diameter: 30

    implicitWidth: diameter
    implicitHeight: diameter
    // Material's Button binds its own paddings, so `padding: 0` is not enough
    // to keep the content item centred; every edge is set explicitly.
    leftPadding: 0
    rightPadding: 0
    topPadding: 0
    bottomPadding: 0
    leftInset: 0
    rightInset: 0
    topInset: 0
    bottomInset: 0
    focusPolicy: Qt.NoFocus

    Accessible.name: tip

    contentItem: Item {
        AppIcon {
            anchors.centerIn: parent
            name: root.iconName
            width: Math.round(root.diameter * 0.58)
            height: width
            mirrored: root.mirrorIcon
            color: !root.enabled ? theme.faint
                : root.primary ? theme.accentForeground
                : root.danger ? theme.danger
                : root.active ? theme.accent
                : theme.text
        }
    }
    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: root.primary && root.enabled
            ? Qt.darker(theme.accent, root.down ? 1.2 : root.hovered ? 1.08 : 1)
            : root.down || root.hovered ? theme.hover
            : root.active ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.14)
            : "transparent"
        border.width: root.active && !root.primary ? 1 : 0
        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.4)
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    ToolTip.visible: hovered && root.tip !== ""
    ToolTip.text: root.tip
    ToolTip.delay: 400
}
