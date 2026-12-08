import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as Format

// The wide window: every note as a tinted tile on a bento board. Nothing is
// open until a tile is picked; the note then arrives in a frame over the
// board, the way Google Keep opens a note. The tiles are a masonry: heights
// follow the notes, but each tile drops into the shortest column, so the
// gaps between them stay even instead of leaving holes under a short row.
// The list and the two-pane editor still serve the narrow window.
Rectangle {
    id: board
    objectName: "board"
    color: theme.background

    signal attemptSelect(string id)
    signal attemptNew()
    signal noteActionRequested(string action, string id)
    signal emptyTrashRequested()

    readonly property bool textFocus: search.activeFocus
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property int gap: 14
    readonly property int minCardWidth: 250
    readonly property string filterTitle:
        backend.filter === "archive" ? qsTr("Archive")
        : backend.filter === "trash" ? qsTr("Trash")
                                     : qsTr("Notes")

    // The board drops a column as the window narrows rather than squeezing
    // tiles past reading width. Every tile keeps the same width; only its
    // height follows the note, inside the range NoteCard allows.
    readonly property real gridWidth: Math.max(0, scroller.width - 10)
    readonly property int columns: Math.max(1, Math.min(5,
        Math.floor((gridWidth + gap) / (minCardWidth + gap))))
    readonly property real columnWidth: columns > 0
        ? (gridWidth - gap * (columns - 1)) / columns : gridWidth

    // Heights settle over a few frames while text wraps, so the columns are
    // rebuilt once per pass instead of on every single height change.
    function scheduleMasonry() {
        masonryTimer.restart()
    }
    onColumnsChanged: scheduleMasonry()
    onColumnWidthChanged: scheduleMasonry()

    function focusSearch() {
        search.forceActiveFocus()
        search.selectAll()
    }
    function clearSearch() {
        search.text = ""
        backend.setSearch("")
        search.focus = false
    }
    function showNoteMenu(note) {
        noteMenu.note = note
        noteMenu.close()
        noteMenu.popup()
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

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 28
        anchors.rightMargin: 28
        anchors.topMargin: 20
        anchors.bottomMargin: 16
        spacing: 14

        // The search takes the full width of the board, with the new-note plus
        // button at the far right of the same row.
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            TextField {
                id: search
                objectName: "boardSearch"
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                leftPadding: 14
                rightPadding: 14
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
                    color: theme.panel
                    radius: Math.min(6, theme.radius + 2)
                    border.width: search.activeFocus ? 2 : 1
                    border.color: search.activeFocus ? theme.accent : theme.border
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Search notes")
                        color: theme.faint
                        font.pixelSize: 13
                        visible: search.text.length === 0
                    }
                }
            }

            BusyIndicator {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                visible: backend.saving
                running: visible
            }

            NewNoteButton {
                diameter: 38
                enabled: backend.canWrite && !backend.saving
                onClicked: board.attemptNew()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                text: board.filterTitle
                color: theme.text
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Label {
                text: qsTr("%n note", "", backend.count)
                color: theme.faint
                font.pixelSize: 11
                Layout.alignment: Qt.AlignVCenter
            }
            Item { Layout.fillWidth: true }
            IconButton {
                objectName: "emptyTrashButton"
                visible: backend.filter === "trash" && backend.trashCount > 0
                diameter: 28
                iconName: "delete"
                danger: true
                tip: qsTr("Empty trash")
                enabled: backend.canWrite && !backend.saving
                Layout.alignment: Qt.AlignVCenter
                onClicked: board.emptyTrashRequested()
            }
            Label {
                text: backend.lastSync > 0 ? qsTr("Synced %1").arg(board.timeText(backend.lastSync))
                                           : qsTr("Not synced yet")
                color: theme.faint
                font.pixelSize: 11
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Flickable {
                id: scroller
                anchors.fill: parent
                contentWidth: width
                contentHeight: grid.height + 28
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                Item {
                    id: grid
                    width: board.gridWidth
                    height: 0

                    // Every tile keeps the height its note earns, and each one
                    // drops into whichever column is shortest at that moment.
                    // That is what keeps the gaps even: Flow would fill a row
                    // and leave a hole under every short tile beside a tall one.
                    function relayout() {
                        const count = cards.count
                        if (count === 0) {
                            height = 0
                            return
                        }
                        const cols = board.columns
                        const heights = []
                        for (let c = 0; c < cols; ++c)
                            heights.push(0)
                        for (let i = 0; i < count; ++i) {
                            const card = cards.itemAt(i)
                            if (!card)
                                continue
                            let column = 0
                            for (let c = 1; c < cols; ++c)
                                if (heights[c] < heights[column])
                                    column = c
                            const visual = board.rtl ? cols - 1 - column : column
                            card.x = visual * (board.columnWidth + board.gap)
                            card.y = heights[column]
                            heights[column] += card.height + board.gap
                        }
                        let tallest = 0
                        for (let c = 0; c < cols; ++c)
                            tallest = Math.max(tallest, heights[c])
                        height = Math.max(0, tallest - board.gap)
                    }

                    Component.onCompleted: board.scheduleMasonry()

                    Repeater {
                        id: cards
                        model: backend.notes
                        onCountChanged: board.scheduleMasonry()
                        delegate: NoteCard {
                            required property var modelData

                            objectName: "boardNoteCard"
                            width: board.columnWidth
                            note: modelData
                            selected: backend.selectedId === modelData.id
                            // Wrapping changes a tile's height after it is
                            // created; the columns follow on the next pass.
                            onHeightChanged: board.scheduleMasonry()
                            onClicked: board.attemptSelect(modelData.id)
                            onMenuRequested: board.showNoteMenu(modelData)
                        }
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                width: Math.min(parent.width - 64, 400)
                visible: backend.notes.length === 0
                text: backend.search.trim() !== "" ? qsTr("No notes match your search.")
                    : backend.filter === "trash" ? qsTr("The trash is empty.")
                    : backend.filter === "archive" ? qsTr("Nothing is archived.")
                    : qsTr("No notes yet. Press Ctrl N to start one.")
                color: theme.faint
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }

    Timer {
        id: masonryTimer
        interval: 0
        onTriggered: grid.relayout()
    }

    NoteMenu {
        id: noteMenu
        objectName: "boardNoteMenu"
        onActionRequested: (action, id) => board.noteActionRequested(action, id)
    }
}
