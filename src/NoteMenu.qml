import QtQuick
import QtQuick.Controls

// The note under the pointer. The window selects the note and then runs the
// action, so unsaved changes are handled exactly as they are for a click.
// Trashed notes get Restore and Delete forever; archived notes get Unarchive.
// Shared by the bento board and the list.
Menu {
    id: root
    objectName: "noteMenu"
    property var note: null
    signal actionRequested(string action, string id)

    readonly property bool trashed: note !== null && note.trashed
    readonly property bool archived: note !== null && note.archived

    width: 190
    padding: 4
    background: Rectangle {
        color: theme.raised
        radius: Math.min(4, theme.radius)
        border.width: 1
        border.color: theme.border
    }

    // A hidden row must not leave a gap: the menu lays out every delegate,
    // whether it is visible or not, so collapse it to no height.
    component ContextItem: ThemedMenuItem {
        implicitHeight: visible ? 32 : 0
        height: implicitHeight
    }

    ContextItem {
        visible: root.note !== null && !root.trashed
        text: root.note && root.note.pinned ? qsTr("Unpin") : qsTr("Pin")
        enabled: backend.canWrite
        onTriggered: root.actionRequested("pin", root.note.id)
    }
    ContextItem {
        visible: root.note !== null && !root.trashed
        text: root.archived ? qsTr("Unarchive") : qsTr("Archive")
        enabled: backend.canWrite
        onTriggered: root.actionRequested("archive", root.note.id)
    }
    ContextItem {
        visible: root.trashed
        text: qsTr("Restore")
        enabled: backend.canWrite
        onTriggered: root.actionRequested("restore", root.note.id)
    }
    ContextItem {
        visible: root.note !== null && !root.trashed
        text: qsTr("Trash")
        enabled: backend.canWrite
        onTriggered: root.actionRequested("trash", root.note.id)
    }
    ContextItem {
        visible: root.trashed
        text: qsTr("Delete forever")
        enabled: backend.canWrite
        onTriggered: root.actionRequested("delete", root.note.id)
    }
    ContextItem {
        visible: root.note !== null && !root.trashed
        text: qsTr("Share link")
        enabled: backend.canWrite
        onTriggered: root.actionRequested("share", root.note.id)
    }
}
