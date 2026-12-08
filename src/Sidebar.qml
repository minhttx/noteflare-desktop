import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as Format

Rectangle {
    id: root
    objectName: "sidebar"
    color: theme.panel

    readonly property bool textFocus: search.activeFocus
    readonly property bool searchFocus: search.activeFocus
    signal attemptSelect(string id)
    signal attemptNew()
    signal syncRequested()
    signal lockRequested()
    signal changeServerRequested()
    signal shortcutsRequested()
    signal quitRequested()
    signal noteActionRequested(string action, string id)
    signal emptyTrashRequested()

    function focusSearch() {
        search.forceActiveFocus()
        search.selectAll()
    }
    function clearSearch() {
        search.text = ""
        backend.setSearch("")
        search.focus = false
    }
    function timeText(ms) {
        const language = translator.language
        return Format.dateTime(ms, language)
    }

    Connections {
        target: backend
        function onSearchChanged() {
            if (search.text !== backend.search)
                search.text = backend.search
        }
    }
    Component.onCompleted: search.text = backend.search

    // Opening the row's menu keeps the row under the pointer, and the window
    // decides whether it can switch notes before acting on the choice.
    function showNoteMenu(note) {
        noteMenu.note = note
        noteMenu.close()
        noteMenu.popup()
    }

    Rectangle {
        width: 1
        height: parent.height
        anchors.right: parent.right
        color: theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 17
        anchors.topMargin: 18
        anchors.bottomMargin: 14
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: qsTr("NoteFlare")
                color: theme.text
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }

            BusyIndicator {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                visible: backend.saving
                running: visible
            }

            Button {
                id: menuButton
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                flat: true
                leftPadding: 0
                rightPadding: 0
                topPadding: 0
                bottomPadding: 0
                leftInset: 0
                rightInset: 0
                topInset: 0
                bottomInset: 0
                focusPolicy: Qt.NoFocus
                contentItem: Item {
                    AppIcon {
                        anchors.centerIn: parent
                        name: "menu"
                        width: 16
                        height: 16
                        color: menuButton.hovered ? theme.text : theme.muted
                    }
                }
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: menuButton.down ? theme.hover
                        : menuButton.hovered ? theme.hover : "transparent"
                }
                onClicked: menu.open()
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                ToolTip.visible: menuButton.hovered
                ToolTip.delay: 400
                ToolTip.text: qsTr("Menu")

                Menu {
                    id: menu
                    objectName: "appMenu"
                    y: menuButton.height + 4
                    width: 190
                    padding: 4
                    background: Rectangle {
                        color: theme.raised
                        radius: Math.min(4, theme.radius)
                        border.width: 1
                        border.color: theme.border
                    }
                    ThemedMenuItem {
                        text: qsTr("Sync now")
                        enabled: !backend.saving
                        onTriggered: root.syncRequested()
                    }
                    ThemedMenuItem {
                        text: qsTr("Lock")
                        onTriggered: root.lockRequested()
                    }
                    ThemedMenuItem {
                        text: qsTr("Change server")
                        onTriggered: root.changeServerRequested()
                    }
                    MenuSeparator {}
                    ThemedMenuItem {
                        text: qsTr("Keyboard shortcuts")
                        onTriggered: root.shortcutsRequested()
                    }
                    ThemedMenuItem {
                        text: qsTr("Quit")
                        onTriggered: root.quitRequested()
                    }
                }
            }

            IconButton {
                objectName: "emptyTrashButton"
                visible: backend.filter === "trash" && backend.trashCount > 0
                diameter: 30
                iconName: "delete"
                danger: true
                tip: qsTr("Empty trash")
                enabled: backend.canWrite && !backend.saving
                onClicked: root.emptyTrashRequested()
            }

            NewNoteButton {
                objectName: "compactNewNote"
                diameter: 30
                enabled: backend.canWrite && !backend.saving
                onClicked: root.attemptNew()
            }
        }

        Label {
            Layout.fillWidth: true
            text: backend.account
            color: theme.faint
            font.pixelSize: 11
            elide: Text.ElideRight
            visible: text !== ""
        }

        TextField {
            id: search
            objectName: "sidebarSearch"
            Layout.fillWidth: true
            Layout.preferredHeight: 36
            leftPadding: 12
            rightPadding: 12
            topPadding: 0
            bottomPadding: 0
            verticalAlignment: TextInput.AlignVCenter
            color: theme.text
            font.pixelSize: 13
            selectionColor: theme.accent
            selectedTextColor: theme.accentForeground
            onTextChanged: if (text !== backend.search) backend.setSearch(text)
            onAccepted: backend.setSearch(text)
            background: Rectangle {
                color: theme.background
                radius: Math.min(4, theme.radius)
                border.width: search.activeFocus ? 2 : 1
                border.color: search.activeFocus ? theme.accent : theme.border
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Search notes")
                    color: theme.faint
                    font.pixelSize: 13
                    visible: search.text.length === 0
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: list
                anchors.fill: parent
                clip: true
                spacing: 2
                model: backend.notes
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: NoteRow {
                    width: list.width
                    note: modelData
                    selected: backend.selectedId === modelData.id
                    onClicked: root.attemptSelect(modelData.id)
                    onMenuRequested: root.showNoteMenu(modelData)
                }
            }

            Label {
                anchors.centerIn: parent
                width: parent.width - 32
                visible: list.count === 0
                text: backend.search.trim() !== "" ? qsTr("No notes match your search.")
                                                   : backend.filter === "trash" ? qsTr("The trash is empty.")
                                                   : backend.filter === "archive" ? qsTr("Nothing is archived.")
                                                   : qsTr("No notes yet. Press Ctrl N to start one.")
                color: theme.faint
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: qsTr("%n note", "", backend.count)
                color: theme.faint
                font.pixelSize: 11
            }
            Item { Layout.fillWidth: true }
            Label {
                text: backend.lastSync > 0 ? qsTr("Synced %1").arg(root.timeText(backend.lastSync))
                                           : qsTr("Not synced yet")
                color: theme.faint
                font.pixelSize: 11
            }
        }
    }

    // The note under the pointer: four actions, no dialogs of its own. The
    // window selects the note and then runs the action, so unsaved changes are
    // handled exactly as they are for a click.
    NoteMenu {
        id: noteMenu
        onActionRequested: (action, id) => root.noteActionRequested(action, id)
    }
}
