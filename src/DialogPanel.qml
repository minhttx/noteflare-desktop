import QtQuick

// Every dialog's panel: a raised surface, a quiet border, and the corners
// Hyprland gives windows (sharp on Omarchy's default).
Rectangle {
    color: theme.raised
    border.width: 1
    border.color: theme.border
    radius: theme.radius
}
