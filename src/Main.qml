import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "Format.js" as Format

ApplicationWindow {
    id: win
    width: 1180
    height: 800
    minimumWidth: 420
    minimumHeight: 560
    visible: true
    title: backend.account !== "" ? "NoteFlare — " + backend.account : "NoteFlare"

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius
    color: theme.background
    palette.window: theme.panel
    palette.base: theme.background
    palette.text: theme.text
    palette.placeholderText: theme.faint
    palette.windowText: theme.text
    palette.button: theme.raised
    palette.buttonText: theme.text
    palette.highlight: theme.accent
    palette.highlightedText: theme.accentForeground

    readonly property bool ready: backend.state === "ready"
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color accent: theme.accent
    readonly property color accentForeground: theme.accentForeground
    readonly property bool typing: access.textFocus || board.textFocus
        || (win.compact ? sidebar.textFocus || editor.textFocus
                        : framedEditor.item !== null && framedEditor.item.textFocus)

    // A third of a wide screen is too narrow for two panes, so below this
    // width the list and the open note take turns filling the window: the
    // list first, and one tap opens the note over it. Wider windows show the
    // bento board, and a note opens in a frame over its tiles.
    readonly property bool compact: width < 760
    property bool compactEditor: false
    property bool noteViewOpen: false
    // The note that was open when the connection dropped reopens after the
    // passphrase screen, so editing continues exactly where it stopped.
    property bool returningFromReconnect: false

    onCompactChanged: {
        if (compact) {
            // Keep reading the note that was open when the window narrowed.
            compactEditor = noteViewOpen
            noteViewOpen = false
            // The phone-sized rail always starts folded, so the list has the
            // window to itself.
            if (mobileNav)
                mobileNav.collapsed = true
        } else {
            compactEditor = false
        }
    }

    // Quitting, changing notes or changing server asks first when there are
    // unsaved changes. One pending action keeps the question short.
    property string pendingAction: ""
    property bool discardPrompt: false
    property bool quitPrompt: false
    property bool deletePrompt: false
    property bool emptyTrashPrompt: false
    property bool conflictVisible: false
    property bool actionAfterSave: false
    property bool quitting: false
    property bool shareVisible: false
    property bool shareUnavailable: false
    property string shareUrl: ""
    property string shareReason: ""
    property string conflictMineTitle: ""
    property string conflictMineBody: ""
    property string conflictTheirsTitle: ""
    property string conflictTheirsBody: ""

    function openNoteView() {
        if (win.compact) {
            // The rail is only a drawer here; it folds before the note takes
            // the whole window.
            if (mobileNav)
                mobileNav.collapsed = true
            win.compactEditor = true
        } else {
            win.noteViewOpen = true
        }
    }
    function closeNoteView() {
        win.noteViewOpen = false
        win.compactEditor = false
    }
    function attemptSelect(id) {
        if (id === backend.selectedId) {
            openNoteView()
            return
        }
        if (backend.dirty) {
            pendingAction = "select:" + id
            discardPrompt = true
        } else {
            backend.selectNote(id)
            openNoteView()
        }
    }
    function attemptNew() {
        if (!backend.canWrite)
            return
        if (backend.dirty) {
            pendingAction = "new"
            discardPrompt = true
        } else {
            backend.newNote()
            openNoteView()
        }
    }
    // A context-menu choice belongs to the row it was opened on, so the note
    // is selected first when it isn't the open one. The pending action runs
    // after the save-or-discard question, like every other switch.
    function attemptNoteAction(action, id) {
        if (id === backend.selectedId) {
            runNoteAction(action, id)
            return
        }
        if (backend.dirty) {
            pendingAction = "note:" + action + ":" + id
            discardPrompt = true
            return
        }
        backend.selectNote(id)
        runNoteAction(action, id)
    }
    function runNoteAction(action, id) {
        // The menu's note may have gone while the question was open; never act
        // on whatever happens to be selected instead.
        if (id !== backend.selectedId)
            return
        if (action === "pin")
            backend.togglePinned()
        else if (action === "archive")
            backend.toggleArchived()
        else if (action === "trash")
            backend.trashSelected()
        else if (action === "restore")
            backend.restoreSelected()
        else if (action === "delete")
            win.deletePrompt = true
        else if (action === "share")
            backend.shareSelected()
    }
    function attemptChangeServer() {
        if (backend.dirty) {
            pendingAction = "changeServer"
            discardPrompt = true
        } else {
            backend.changeServer()
        }
    }
    function requestQuit() {
        if (backend.dirty) {
            pendingAction = "quit"
            discardPrompt = true
            return
        }
        forceQuit()
    }
    // Closing the window is what reliably ends the app (quitOnLastWindowClosed);
    // Qt.quit() alone has proven ignorable in a live session, so it's the
    // backstop. The quitting flag stops onClosing from asking twice.
    function forceQuit() {
        quitting = true
        win.close()
        Qt.quit()
    }
    function runPending() {
        const action = pendingAction
        pendingAction = ""
        if (action === "quit")
            forceQuit()
        else if (action === "new") {
            backend.newNote()
            openNoteView()
        } else if (action === "changeServer")
            backend.changeServer()
        else if (action.indexOf("select:") === 0) {
            backend.selectNote(action.substring(7))
            openNoteView()
        }
        else if (action.indexOf("note:") === 0) {
            const rest = action.substring(5)
            const split = rest.indexOf(":")
            backend.selectNote(rest.substring(split + 1))
            runNoteAction(rest.substring(0, split), rest.substring(split + 1))
        }
    }
    function saveAndContinue() {
        actionAfterSave = true
        backend.saveDraft()
    }
    function stepSelection(delta) {
        const notes = backend.notes
        if (notes.length === 0)
            return
        let current = -1
        for (let i = 0; i < notes.length; ++i)
            if (notes[i].id === backend.selectedId)
                current = i
        const next = Math.max(0, Math.min(notes.length - 1, current + delta))
        if (next !== current)
            attemptSelect(notes[next].id)
    }
    function timeText(ms) {
        // Reading the language keeps date bindings live across a switch.
        const language = translator.language
        return Format.dateTime(ms, language)
    }

    onClosing: (close) => {
        if (win.quitting)
            return
        if (backend.dirty) {
            close.accepted = false
            pendingAction = "quit"
            discardPrompt = true
            return
        }
        forceQuit()
    }

    Connections {
        target: backend
        function onConflictRaised(mineTitle, mineBody, theirsTitle, theirsBody) {
            win.conflictMineTitle = mineTitle
            win.conflictMineBody = mineBody
            win.conflictTheirsTitle = theirsTitle
            win.conflictTheirsBody = theirsBody
            win.conflictVisible = true
        }
        function onSavingChanged() {
            if (backend.saving || !win.actionAfterSave)
                return
            if (!backend.dirty) {
                win.actionAfterSave = false
                win.runPending()
            } else {
                win.actionAfterSave = false
            }
        }
        function onSelectionChanged() {
            // Nothing left to read, so the board or the list is the only
            // sensible screen.
            if (!backend.hasSelection) {
                win.noteViewOpen = false
                win.compactEditor = false
            }
        }
        function onStateChanged() {
            if (backend.state === "reconnect") {
                win.returningFromReconnect = win.noteViewOpen || win.compactEditor
                win.closeNoteView()
            } else if (backend.state === "ready" && win.returningFromReconnect) {
                win.returningFromReconnect = false
                if (backend.hasSelection)
                    win.openNoteView()
            } else if (backend.state !== "ready") {
                // Locking or changing server starts again at the board or list.
                win.returningFromReconnect = false
                win.closeNoteView()
            }
        }
        function onShareReady(url) {
            win.shareReason = ""
            win.shareUnavailable = false
            win.shareUrl = url
            win.shareVisible = true
        }
        function onShareUnavailable(reason) {
            win.shareUrl = ""
            win.shareReason = reason
            win.shareUnavailable = true
            win.shareVisible = true
        }
    }

    // The content is mirrored for right-to-left languages; the translator sets
    // the application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true

        // The phone-sized rail: folded to a strip beside the list, and floating
        // over the list once it opens. A tap on the scrim folds it again.
        // Declared before the content so the layout's enabled state can see it.
        Rectangle {
            id: mobileScrim
            anchors.fill: parent
            visible: mobileNav.visible && !mobileNav.collapsed
            color: "#66000000"
            z: 14

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                preventStealing: true
                onClicked: mobileNav.collapsed = true
                onWheel: (wheel) => wheel.accepted = true
            }
        }

        NavSidebar {
            id: mobileNav
            objectName: "mobileNavSidebar"
            visible: win.ready && win.compact && !win.compactEditor
            floating: true
            collapsed: true
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            z: 18
            onSyncRequested: () => backend.refresh()
            onLockRequested: () => backend.lock()
            onChangeServerRequested: () => win.attemptChangeServer()
            onShortcutsRequested: () => win.shortcutsVisible = true
            onQuitRequested: () => win.requestQuit()
        }

        RowLayout {
            anchors.fill: parent
            spacing: 0
            // Nothing behind an open note or a floating rail can be clicked,
            // tabbed to, or scrolled.
            enabled: !(win.noteViewOpen && !win.compact)
                && !(mobileNav.visible && !mobileNav.collapsed)

            // The phone-sized rail keeps its folded strip beside the list; the
            // open rail floats above the list instead of squeezing it.
            Item {
                visible: win.ready && win.compact && !win.compactEditor
                Layout.preferredWidth: 56
                Layout.fillHeight: true
            }

            Sidebar {
                id: sidebar
                visible: win.ready && win.compact && !win.compactEditor
                Layout.fillWidth: true
                Layout.fillHeight: true
                onAttemptSelect: (id) => win.attemptSelect(id)
                onAttemptNew: () => win.attemptNew()
                onSyncRequested: () => backend.refresh()
                onLockRequested: () => backend.lock()
                onChangeServerRequested: () => win.attemptChangeServer()
                onShortcutsRequested: () => win.shortcutsVisible = true
                onQuitRequested: () => win.requestQuit()
                onNoteActionRequested: (action, id) => win.attemptNoteAction(action, id)
                onEmptyTrashRequested: () => win.emptyTrashPrompt = true
            }

            EditorPane {
                id: editor
                objectName: "editorPane"
                visible: win.ready && win.compact && win.compactEditor
                compact: true
                Layout.fillWidth: true
                Layout.fillHeight: true
                onAttemptNew: () => win.attemptNew()
                onDeleteRequested: () => win.deletePrompt = true
                onBackRequested: win.compactEditor = false
            }

            NavSidebar {
                id: nav
                visible: win.ready && !win.compact
                Layout.fillHeight: true
                onSyncRequested: () => backend.refresh()
                onLockRequested: () => backend.lock()
                onChangeServerRequested: () => win.attemptChangeServer()
                onShortcutsRequested: () => win.shortcutsVisible = true
                onQuitRequested: () => win.requestQuit()
            }

            Board {
                id: board
                visible: win.ready && !win.compact
                Layout.fillWidth: true
                Layout.fillHeight: true
                onAttemptSelect: (id) => win.attemptSelect(id)
                onAttemptNew: () => win.attemptNew()
                onNoteActionRequested: (action, id) => win.attemptNoteAction(action, id)
                onEmptyTrashRequested: () => win.emptyTrashPrompt = true
            }

            AccessPanel {
                id: access
                visible: !win.ready
                Layout.fillWidth: true
                Layout.fillHeight: true
                onKeepEditingOffline: {
                    // The pending action belonged to the save that couldn't
                    // reach the server; keeping the draft cancels it.
                    win.actionAfterSave = false
                    win.pendingAction = ""
                    backend.stayOffline()
                }
            }
        }

        // The note opened from the board sits in a frame over the whole window,
        // sidebar included, so getting back is a single click beside it or on
        // the dimmed background.
        Item {
            id: noteView
            anchors.fill: parent
            visible: win.ready && !win.compact && win.noteViewOpen && backend.hasSelection
            z: 10

            readonly property int frameWidth:
                Math.max(360, Math.min(1080, width - 96))
            readonly property int frameHeight: Math.max(360, height - 96)
            readonly property int frameX: Math.round((width - frameWidth) / 2)
            readonly property int frameY: Math.round((height - frameHeight) / 2)

            // The dimmed background both closes the note and keeps the board
            // and the rail from receiving clicks, hovers or wheel scrolling.
            Rectangle {
                anchors.fill: parent
                color: "#99000000"

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                    preventStealing: true
                    onClicked: win.closeNoteView()
                    onWheel: (wheel) => wheel.accepted = true
                }
            }

            // A dark edge under the frame, standing in for a shadow.
            Rectangle {
                x: noteView.frameX
                y: noteView.frameY + 8
                width: noteView.frameWidth
                height: noteView.frameHeight
                radius: Math.min(8, Math.max(4, theme.radius * 2))
                color: "#66000000"
            }

            Rectangle {
                id: noteFrame
                x: noteView.frameX
                y: noteView.frameY
                width: noteView.frameWidth
                height: noteView.frameHeight
                color: theme.background
                radius: Math.min(8, Math.max(4, theme.radius * 2))
                border.width: 1
                border.color: theme.border

                Loader {
                    id: framedEditor
                    anchors.fill: parent
                    anchors.margins: 1
                    active: noteView.visible
                    sourceComponent: Component {
                        EditorPane {
                            objectName: "framedEditor"
                            compact: false
                            framed: true
                            color: "transparent"
                            onAttemptNew: () => win.attemptNew()
                            onDeleteRequested: () => win.deletePrompt = true
                            onBackRequested: win.closeNoteView()
                        }
                    }
                }
            }
        }

        // A failing request is reported in the window, never hidden behind a
        // quieter status line.
        Rectangle {
            id: errorBanner
            visible: win.ready && backend.error !== ""
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.topMargin: 16
            width: Math.min(parent.width - 64, errorLabel.implicitWidth + 52)
            height: errorLabel.implicitHeight + 24
            radius: Math.min(4, theme.radius)
            color: theme.dangerBackground
            border.width: 1
            border.color: theme.mix(theme.dangerBackground, theme.danger, 0.55)
            z: 20

            Label {
                id: errorLabel
                anchors.centerIn: parent
                width: Math.min(implicitWidth, errorBanner.width - 52)
                text: backend.error
                color: theme.danger
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }
            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 6
                width: 20
                height: 20
                radius: Math.min(4, theme.radius)
                color: closeError.hovered ? theme.hover : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "×"
                    color: theme.danger
                    font.pixelSize: 15
                }
                HoverHandler { id: closeError; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: backend.dismissError() }
            }
        }

        // A short confirmation of what just happened (saved, merged, restored).
        Rectangle {
            visible: win.ready && backend.notice !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 22
            width: noticeLabel.implicitWidth + 32
            height: 36
            radius: Math.min(4, theme.radius)
            color: theme.raised
            border.width: 1
            border.color: theme.border
            z: 15

            Label {
                id: noticeLabel
                anchors.centerIn: parent
                text: backend.notice
                color: theme.text
                font.pixelSize: 13
            }
        }

        ConfirmDialog {
            id: discardDialog
            visible: win.discardPrompt
            title: qsTr("Unsaved changes")
            message: qsTr("This note has changes that haven't been saved. Save them, or discard them and continue?")
            buttons: [
                { text: qsTr("Cancel"), mnemonic: "C" },
                { text: qsTr("Discard"), mnemonic: "D" },
                { text: qsTr("Save"), mnemonic: "S", primary: true }
            ]
            initialFocus: 2
            onDismissed: win.discardPrompt = false
            onChosen: (index) => {
                win.discardPrompt = false
                if (index === 1) {
                    backend.discardDraft()
                    win.runPending()
                } else if (index === 2) {
                    win.saveAndContinue()
                } else {
                    win.pendingAction = ""
                }
            }
        }

        ConfirmDialog {
            id: deleteDialog
            visible: win.deletePrompt
            title: qsTr("Delete forever")
            message: qsTr("This note is in the trash. Deleting it forever can't be undone.")
            buttons: [
                { text: qsTr("Cancel"), mnemonic: "C" },
                { text: qsTr("Delete forever"), mnemonic: "D", primary: true }
            ]
            onDismissed: win.deletePrompt = false
            onChosen: (index) => {
                win.deletePrompt = false
                if (index === 1)
                    backend.deleteSelected()
            }
        }

        ConfirmDialog {
            id: emptyTrashDialog
            visible: win.emptyTrashPrompt
            title: qsTr("Empty trash")
            message: qsTr("Delete every note in the trash forever? This can't be undone.")
            buttons: [
                { text: qsTr("Cancel"), mnemonic: "C" },
                { text: qsTr("Empty trash"), mnemonic: "E", primary: true }
            ]
            onDismissed: win.emptyTrashPrompt = false
            onChosen: (index) => {
                win.emptyTrashPrompt = false
                if (index === 1)
                    backend.emptyTrash()
            }
        }

        ConflictDialog {
            id: conflictDialog
            visible: win.conflictVisible
            mineTitle: win.conflictMineTitle
            mineBody: win.conflictMineBody
            theirsTitle: win.conflictTheirsTitle
            theirsBody: win.conflictTheirsBody
            onResolved: (choice) => {
                win.conflictVisible = false
                backend.resolveConflict(choice)
            }
            onDismissed: win.conflictVisible = false
        }

        ShortcutsOverlay {
            id: shortcutsOverlay
            visible: win.shortcutsVisible
            onDismissed: win.shortcutsVisible = false
        }

        ShareDialog {
            id: shareDialog
            visible: win.shareVisible
            unavailable: win.shareUnavailable
            url: win.shareUrl
            reason: win.shareReason
            onDismissed: win.shareVisible = false
        }
    }

    property bool shortcutsVisible: false

    Shortcut {
        sequence: "Ctrl+N"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.discardPrompt && !win.conflictVisible
            && !win.shortcutsVisible && !win.shareVisible
        onActivated: win.attemptNew()
    }
    Shortcut {
        sequence: "Ctrl+S"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.shortcutsVisible && !win.shareVisible
        onActivated: backend.saveDraft()
    }
    Shortcut {
        sequence: "Ctrl+E"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing && !win.shortcutsVisible
            && (win.compact ? win.compactEditor : win.noteViewOpen)
        onActivated: {
            const pane = win.compact ? editor : framedEditor.item
            if (pane)
                pane.preview = !pane.preview
        }
    }
    Shortcut {
        sequence: "Ctrl+F"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.shortcutsVisible
        onActivated: {
            if (win.compact) {
                win.compactEditor = false
                sidebar.focusSearch()
            } else {
                win.closeNoteView()
                board.focusSearch()
            }
        }
    }
    Shortcut {
        sequence: "Ctrl+R"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.shortcutsVisible
        onActivated: backend.refresh()
    }
    Shortcut {
        sequence: "Ctrl+1"
        context: Qt.ApplicationShortcut
        enabled: win.ready
        onActivated: backend.setFilter("notes")
    }
    Shortcut {
        sequence: "Ctrl+2"
        context: Qt.ApplicationShortcut
        enabled: win.ready
        onActivated: backend.setFilter("archive")
    }
    Shortcut {
        sequence: "Ctrl+3"
        context: Qt.ApplicationShortcut
        enabled: win.ready
        onActivated: backend.setFilter("trash")
    }
    Shortcut {
        sequence: "Ctrl+P"
        context: Qt.ApplicationShortcut
        enabled: win.ready && backend.hasSelection
        onActivated: backend.togglePinned()
    }
    Shortcut {
        sequence: "Ctrl+Shift+A"
        context: Qt.ApplicationShortcut
        enabled: win.ready && backend.hasSelection
        onActivated: backend.toggleArchived()
    }
    Shortcut {
        sequence: "Ctrl+Shift+T"
        context: Qt.ApplicationShortcut
        enabled: win.ready && backend.hasSelection
        onActivated: backend.draftTrashed ? backend.restoreSelected() : backend.trashSelected()
    }
    Shortcut {
        sequence: "Ctrl+Delete"
        context: Qt.ApplicationShortcut
        enabled: win.ready && backend.hasSelection && backend.draftTrashed
        onActivated: win.deletePrompt = true
    }
    Shortcut {
        sequence: "Return"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing && backend.hasSelection
            && !win.discardPrompt && !win.deletePrompt && !win.conflictVisible
            && !win.shortcutsVisible && !win.shareVisible
            && (win.compact ? !win.compactEditor : !win.noteViewOpen)
        onActivated: win.openNoteView()
    }
    Shortcut {
        sequence: "Alt+Up"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing
        onActivated: win.stepSelection(-1)
    }
    Shortcut {
        sequence: "Alt+Down"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing
        onActivated: win.stepSelection(1)
    }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing && backend.dirty && !win.shortcutsVisible
        autoRepeat: false
        onActivated: backend.saveDraft()
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing && !win.discardPrompt && !win.conflictVisible && !win.shortcutsVisible
        autoRepeat: false
        onActivated: win.requestQuit()
    }
    Shortcut {
        sequence: "?"
        context: Qt.ApplicationShortcut
        enabled: win.ready && !win.typing
        onActivated: win.shortcutsVisible = !win.shortcutsVisible
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.shareVisible)
                win.shareVisible = false
            else if (win.shortcutsVisible)
                win.shortcutsVisible = false
            else if (win.conflictVisible)
                win.conflictVisible = false
            else if (win.discardPrompt)
                win.discardPrompt = false
            else if (win.deletePrompt)
                win.deletePrompt = false
            else if (win.emptyTrashPrompt)
                win.emptyTrashPrompt = false
            else if (win.compact && !mobileNav.collapsed)
                mobileNav.collapsed = true
            else if (win.compact && win.compactEditor)
                win.compactEditor = false
            else if (win.noteViewOpen)
                win.closeNoteView()
            else if (win.compact ? sidebar.searchFocus : board.searchFocus) {
                if (win.compact)
                    sidebar.clearSearch()
                else
                    board.clearSearch()
            }
        }
    }
}
