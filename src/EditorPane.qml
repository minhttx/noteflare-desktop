import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import "Format.js" as Format

Rectangle {
    id: root
    color: theme.background

    // Notes open read-only; a new note opens ready to type. Ctrl E, or the
    // Edit button, still switches either way.
    property bool preview: true
    // In a narrow window the note fills the frame, with a way back to the list.
    property bool compact: false
    // On the wide board the note sits in a frame over the tiles, and the same
    // back button closes it.
    property bool framed: false
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft
    // Below this width even the formatting bar's last buttons run out of room,
    // so Attach moves down to the note actions.
    readonly property bool tight: width < 500
    readonly property bool textFocus: titleField.activeFocus || labelsField.activeFocus
        || bodyArea.activeFocus || previewArea.activeFocus
    readonly property bool bodyFocus: bodyArea.activeFocus
    readonly property bool editable: backend.hasSelection && backend.selectedReadable && backend.canWrite
    signal attemptNew()
    signal deleteRequested()
    signal backRequested()

    readonly property var colors: [
        { key: "default", label: qsTr("Default") },
        { key: "sand", label: qsTr("Sand") },
        { key: "sage", label: qsTr("Sage") },
        { key: "sky", label: qsTr("Sky") },
        { key: "lilac", label: qsTr("Lilac") },
        { key: "rose", label: qsTr("Rose") },
        { key: "clay", label: qsTr("Clay") },
        { key: "slate", label: qsTr("Slate") }
    ]

    function focusTitle() {
        titleField.forceActiveFocus()
        titleField.selectAll()
    }
    function timeText(ms) {
        const language = translator.language
        return Format.dateTime(ms, language)
    }

    // --- Markdown formatting -------------------------------------------------
    // The text area holds the note; these helpers edit its text in place so the
    // cursor, selection and undo history stay with the user's own typing.

    function selectionRange() {
        const start = Math.min(bodyArea.selectionStart, bodyArea.selectionEnd)
        const end = Math.max(bodyArea.selectionStart, bodyArea.selectionEnd)
        // selectedText uses paragraph separators for line breaks.
        return { start: start, end: end, text: bodyArea.selectedText.replace(/\u2029/g, "\n") }
    }

    function wrapSelection(open, close, placeholder) {
        if (!root.editable || root.preview)
            return
        bodyArea.forceActiveFocus()
        const range = selectionRange()
        const inner = range.text.length > 0 ? range.text : placeholder
        if (range.end > range.start)
            bodyArea.remove(range.start, range.end)
        bodyArea.insert(range.start, open + inner + close)
        bodyArea.select(range.start + open.length, range.start + open.length + inner.length)
    }

    function insertCodeBlock() {
        root.wrapSelection("```\n", "\n```", "code")
    }

    function insertLink() {
        if (!root.editable || root.preview)
            return
        bodyArea.forceActiveFocus()
        const range = selectionRange()
        const label = range.text.length > 0 ? range.text : "text"
        if (range.end > range.start)
            bodyArea.remove(range.start, range.end)
        const snippet = "[" + label + "](url)"
        bodyArea.insert(range.start, snippet)
        const urlStart = range.start + label.length + 3
        bodyArea.select(urlStart, urlStart + 3)
    }

    // One button per Markdown construct; a press adds the prefix to every
    // selected line, and a second press takes it away again.
    function toggleLinePrefix(kind) {
        if (!root.editable || root.preview)
            return
        bodyArea.forceActiveFocus()

        const patterns = {
            "bullet": /^[-*+]\s+/,
            "numbered": /^\d+\.\s+/,
            "checklist": /^[-*+]\s+\[[ xX]\]\s+/,
            "quote": /^>\s?/,
            "heading": /^#{1,6}\s+/
        }
        const pattern = patterns[kind]
        if (!pattern)
            return

        const text = bodyArea.text
        const range = selectionRange()
        const blockStart = text.lastIndexOf("\n", Math.max(0, range.start - 1)) + 1
        let blockEnd = text.indexOf("\n", range.end)
        if (blockEnd < 0)
            blockEnd = text.length

        const lines = text.substring(blockStart, blockEnd).split("\n")
        const content = lines.filter((line) => line.trim() !== "")
        const already = content.length > 0 && content.every((line) => pattern.test(line.trim()))

        let number = 0
        const edited = lines.map((line) => {
            if (line.trim() === "")
                return line
            const indent = /^\s*/.exec(line)[0]
            const body = line.substring(indent.length)
            if (already)
                return indent + body.replace(pattern, "")
            ++number
            if (kind === "numbered")
                return indent + number + ". " + body
            if (kind === "checklist")
                return indent + "- [ ] " + body
            if (kind === "quote")
                return indent + "> " + body
            if (kind === "heading")
                return indent + "## " + body
            return indent + "- " + body
        })

        const replacement = edited.join("\n")
        bodyArea.remove(blockStart, blockEnd)
        bodyArea.insert(blockStart, replacement)
        bodyArea.select(blockStart, blockStart + replacement.length)
    }

    function insertAttachment(markdown) {
        if (!root.editable)
            return
        root.preview = false
        bodyArea.forceActiveFocus()
        const pos = bodyArea.cursorPosition
        const before = bodyArea.text.substring(0, pos)
        let prefix = ""
        if (before.length > 0 && !before.endsWith("\n"))
            prefix = "\n\n"
        else if (before.length > 0 && !before.endsWith("\n\n"))
            prefix = "\n"
        const snippet = prefix + markdown + "\n"
        bodyArea.insert(pos, snippet)
        bodyArea.cursorPosition = pos + snippet.length
    }

    function attach() {
        if (root.editable && backend.attachments)
            attachDialog.open()
    }

    Connections {
        target: backend
        function onSelectionChanged() {
            root.preview = !backend.draftNew
        }
        function onDraftRevisionChanged() {
            titleField.text = backend.draftTitle
            labelsField.text = backend.draftLabels
            bodyArea.text = backend.draftBody
        }
        function onAttachmentUploaded(markdown) {
            root.insertAttachment(markdown)
        }
    }

    Component.onCompleted: {
        titleField.text = backend.draftTitle
        labelsField.text = backend.draftLabels
        bodyArea.text = backend.draftBody
        // A pane built for a brand-new note starts ready to type; one built
        // for an existing note starts in the preview.
        root.preview = !backend.draftNew
    }

    onPreviewChanged: if (!preview && backend.hasSelection) Qt.callLater(bodyArea.forceActiveFocus)

    // --- empty state ---
    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 420)
        spacing: 10
        visible: !backend.hasSelection

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("A quiet place for your notes")
            color: theme.text
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            text: qsTr("Select a note from the list, or start a new one. Everything is encrypted before it leaves this machine.")
            color: theme.muted
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }
        Item { width: 1; height: 8 }
        Button {
            id: emptyNew
            anchors.horizontalCenter: parent.horizontalCenter
            visible: backend.canWrite
            text: qsTr("New note")
            onClicked: root.attemptNew()
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            contentItem: Label {
                text: emptyNew.text
                color: theme.accentForeground
                font.pixelSize: 13
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 130
                implicitHeight: 36
                radius: Math.min(4, theme.radius)
                color: Qt.darker(theme.accent, emptyNew.down ? 1.2 : emptyNew.hovered ? 1.08 : 1)
            }
        }
    }

    // --- editor ---
    Item {
        anchors.fill: parent
        visible: backend.hasSelection

        ColumnLayout {
            width: Math.min(parent.width - (root.compact ? 24 : 56), 840)
            height: parent.height
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 20
                spacing: 8

                IconButton {
                    visible: root.compact || root.framed
                    iconName: "back"
                    mirrorIcon: root.rtl
                    tip: qsTr("Back to the notes")
                    onClicked: root.backRequested()
                }

                TextField {
                    id: titleField
                    Layout.fillWidth: true
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    color: theme.text
                    selectionColor: theme.accent
                    selectedTextColor: theme.accentForeground
                    readOnly: !root.editable
                    horizontalAlignment: Text.AlignLeft
                    leftPadding: 0
                    rightPadding: 0
                    topPadding: 6
                    bottomPadding: 6
                    onTextChanged: if (text !== backend.draftTitle) backend.setDraftTitle(text)
                    background: Item {
                        Text {
                            anchors.left: root.rtl ? undefined : parent.left
                            anchors.right: root.rtl ? parent.right : undefined
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Title")
                            color: theme.faint
                            font: titleField.font
                            visible: titleField.text.length === 0
                        }
                    }
                }

                IconButton {
                    iconName: "pin"
                    active: backend.draftPinned
                    tip: qsTr("Pin this note (Ctrl P)")
                    enabled: root.editable
                    onClicked: backend.togglePinned()
                }
                IconButton {
                    iconName: "save"
                    primary: true
                    tip: backend.saving ? qsTr("Saving…") : qsTr("Save now (Ctrl S)")
                    enabled: root.editable && backend.dirty && !backend.saving
                    onClicked: backend.saveDraft()
                }
            }

            TextField {
                id: labelsField
                Layout.fillWidth: true
                font.pixelSize: 13
                color: theme.text
                selectionColor: theme.accent
                selectedTextColor: theme.accentForeground
                readOnly: !root.editable
                horizontalAlignment: Text.AlignLeft
                leftPadding: 0
                rightPadding: 0
                topPadding: 4
                bottomPadding: 4
                onTextChanged: if (text !== backend.draftLabels) backend.setDraftLabels(text)
                background: Item {
                    Text {
                        anchors.left: root.rtl ? undefined : parent.left
                        anchors.right: root.rtl ? parent.right : undefined
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Labels, separated by commas")
                        color: theme.faint
                        font: labelsField.font
                        visible: labelsField.text.length === 0
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.colors
                    delegate: Rectangle {
                        required property var modelData
                        width: 17
                        height: 17
                        radius: 8.5
                        color: theme.noteColor(modelData.key)
                        border.width: backend.draftColor === modelData.key ? 2 : 1
                        border.color: backend.draftColor === modelData.key ? theme.text
                            : theme.border
                        opacity: root.editable ? 1 : 0.6
                        HoverHandler { id: swatchHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler {
                            enabled: root.editable
                            onTapped: backend.setDraftColor(modelData.key)
                        }
                        ToolTip.visible: swatchHover.hovered
                        ToolTip.text: modelData.label
                        ToolTip.delay: 400
                    }
                }
                Item { Layout.fillWidth: true }
                Label {
                    text: backend.draftUpdatedAt > 0
                        ? qsTr("Updated %1").arg(root.timeText(backend.draftUpdatedAt)) : ""
                    color: theme.faint
                    font.pixelSize: 11
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.border
            }

            // Markdown formatting, one button per construct. A narrow window
            // scrolls the bar sideways rather than losing its last buttons.
            Flickable {
                id: formatScroll
                objectName: "formatBarScroll"
                Layout.fillWidth: true
                Layout.preferredHeight: formatBar.implicitHeight
                visible: !root.preview
                contentWidth: formatBar.width
                contentHeight: formatBar.implicitHeight
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                interactive: contentWidth > width
                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

                RowLayout {
                    id: formatBar
                    width: Math.max(formatScroll.width, implicitWidth)
                    spacing: root.compact ? 2 : 3

                    FlatButton {
                        text: "B"
                        bold: true
                        tip: qsTr("Bold (Ctrl B)")
                        enabled: root.editable
                        onClicked: root.wrapSelection("**", "**", "text")
                    }
                    FlatButton {
                        text: "I"
                        italic: true
                        tip: qsTr("Italic (Ctrl I)")
                        enabled: root.editable
                        onClicked: root.wrapSelection("*", "*", "text")
                    }
                    FlatButton {
                        text: "H"
                        bold: true
                        tip: qsTr("Heading")
                        enabled: root.editable
                        onClicked: root.toggleLinePrefix("heading")
                    }
                    FlatButton {
                        text: "</>"
                        tip: qsTr("Inline code")
                        enabled: root.editable
                        onClicked: root.wrapSelection("`", "`", "code")
                    }
                    FlatButton {
                        text: "```"
                        tip: qsTr("Code block")
                        enabled: root.editable
                        onClicked: root.insertCodeBlock()
                    }

                    Rectangle {
                        width: 1
                        height: 20
                        color: theme.border
                    }

                    FlatButton {
                        text: "•"
                        tip: qsTr("Bullet list")
                        enabled: root.editable
                        onClicked: root.toggleLinePrefix("bullet")
                    }
                    FlatButton {
                        text: "1."
                        tip: qsTr("Numbered list")
                        enabled: root.editable
                        onClicked: root.toggleLinePrefix("numbered")
                    }
                    FlatButton {
                        text: "☑"
                        tip: qsTr("Checklist")
                        enabled: root.editable
                        onClicked: root.toggleLinePrefix("checklist")
                    }
                    FlatButton {
                        text: "❝"
                        tip: qsTr("Quote")
                        enabled: root.editable
                        onClicked: root.toggleLinePrefix("quote")
                    }
                    IconButton {
                        iconName: "link"
                        diameter: 28
                        tip: qsTr("Insert a link (Ctrl K)")
                        enabled: root.editable
                        onClicked: root.insertLink()
                    }

                    Item { Layout.fillWidth: true }

                    IconButton {
                        visible: !root.tight
                        iconName: "attach"
                        diameter: 28
                        tip: backend.attachments ? qsTr("Attach a file")
                                                 : qsTr("This server doesn't store attachments.")
                        enabled: root.editable && backend.attachments
                        onClicked: root.attach()
                    }
                }
            }

            Rectangle {
                visible: backend.hasSelection && !backend.selectedReadable
                Layout.fillWidth: true
                Layout.preferredHeight: readableLabel.implicitHeight + 20
                radius: Math.min(4, theme.radius)
                color: theme.dangerBackground
                border.width: 1
                border.color: theme.mix(theme.dangerBackground, theme.danger, 0.55)

                Label {
                    id: readableLabel
                    anchors.centerIn: parent
                    width: parent.width - 28
                    text: qsTr("This note couldn't be decrypted with this vault key. It was probably written with a different passphrase.")
                    color: theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 120
                radius: theme.radius
                color: theme.panel
                border.width: 1
                border.color: theme.border
                clip: true

                Label {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.margins: 16
                    z: 0
                    visible: !root.preview && backend.draftBody.length === 0
                    text: qsTr("Write in Markdown…")
                    color: theme.faint
                    font.pixelSize: 15
                }

                ScrollView {
                    id: bodyScroll
                    anchors.fill: parent
                    visible: !root.preview
                    clip: true
                    padding: 16
                    background: Item {}
                    z: 1
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    TextArea {
                        id: bodyArea
                        objectName: "bodyText"
                        width: bodyScroll.availableWidth
                        readOnly: !root.editable
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        font.pixelSize: 15
                        color: theme.text
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        background: Item {}
                        padding: 0
                        onTextChanged: if (text !== backend.draftBody) backend.setDraftBody(text)
                    }
                }

                ScrollView {
                    id: previewScroll
                    anchors.fill: parent
                    visible: root.preview
                    clip: true
                    padding: 16
                    background: Item {}
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    // A read-only TextArea rather than a label, so the rendered
                    // note can be selected and copied like the source.
                    TextArea {
                        id: previewArea
                        objectName: "previewText"
                        width: previewScroll.availableWidth
                        readOnly: true
                        selectByMouse: true
                        selectByKeyboard: true
                        textFormat: TextEdit.RichText
                        wrapMode: TextEdit.Wrap
                        font.pixelSize: 15
                        color: theme.text
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentForeground
                        background: Item {}
                        padding: 0
                        text: {
                            // Reading the revision re-renders when a decrypted
                            // attachment image arrives.
                            backend.attachmentRevision
                            return backend.renderMarkdown(backend.draftBody, theme.accent)
                        }
                        onLinkActivated: (link) => {
                            if (link.indexOf("http://") === 0 || link.indexOf("https://") === 0)
                                Qt.openUrlExternally(link)
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: root.preview && backend.draftBody.trim() === ""
                    text: qsTr("Nothing to preview yet.")
                    color: theme.faint
                    font.pixelSize: 13
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.bottomMargin: 16
                spacing: 6

                IconButton {
                    visible: !backend.draftTrashed
                    iconName: "archive"
                    active: backend.draftArchived
                    tip: qsTr("Move between notes and the archive (Ctrl Shift A)")
                    enabled: root.editable
                    onClicked: backend.toggleArchived()
                }
                IconButton {
                    visible: !backend.draftTrashed
                    iconName: "trash"
                    tip: qsTr("Move to the trash (Ctrl Shift T)")
                    enabled: root.editable
                    onClicked: backend.trashSelected()
                }
                IconButton {
                    visible: backend.draftTrashed
                    iconName: "restore"
                    tip: qsTr("Restore from the trash (Ctrl Shift T)")
                    enabled: root.editable
                    onClicked: backend.restoreSelected()
                }
                IconButton {
                    visible: backend.draftTrashed
                    iconName: "delete"
                    danger: true
                    tip: qsTr("Delete forever (Ctrl Delete)")
                    enabled: root.editable
                    onClicked: root.deleteRequested()
                }
                IconButton {
                    // The formatting bar is too narrow to end with Attach here.
                    visible: root.tight && !backend.draftTrashed
                    iconName: "attach"
                    tip: backend.attachments ? qsTr("Attach a file")
                                             : qsTr("This server doesn't store attachments.")
                    enabled: root.editable && backend.attachments
                    onClicked: root.attach()
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    width: 6
                    height: 6
                    radius: 3
                    color: backend.saving || backend.dirty ? theme.accent : theme.faint
                }
                Label {
                    text: backend.saving ? qsTr("Saving…")
                        : backend.offline ? qsTr("Offline — changes kept on this device")
                        : backend.dirty ? qsTr("Unsaved changes") : qsTr("Saved")
                    color: backend.saving || backend.dirty ? theme.accent : theme.faint
                    font.pixelSize: 11
                }
                IconButton {
                    iconName: root.preview ? "edit" : "preview"
                    tip: qsTr("Switch between Markdown and its preview (Ctrl E)")
                    onClicked: root.preview = !root.preview
                }
            }
        }
    }

    FileDialog {
        id: attachDialog
        title: qsTr("Attach a file")
        onAccepted: backend.attachFile(selectedFile)
    }

    // Formatting keys only fire while the note body has focus, so they can't
    // swallow a shortcut meant for the list or the search field.
    Shortcut {
        sequence: "Ctrl+B"
        enabled: root.editable && root.bodyFocus && !root.preview
        onActivated: root.wrapSelection("**", "**", "text")
    }
    Shortcut {
        sequence: "Ctrl+I"
        enabled: root.editable && root.bodyFocus && !root.preview
        onActivated: root.wrapSelection("*", "*", "text")
    }
    Shortcut {
        sequence: "Ctrl+K"
        enabled: root.editable && root.bodyFocus && !root.preview
        onActivated: root.insertLink()
    }

    // A button in the app's own palette; the window is not a dialog, so these
    // stay compact and quiet.
    component FlatButton: Button {
        id: control
        property bool primary: false
        property bool danger: false
        property bool bold: false
        property bool italic: false
        property string tip: ""

        text: ""
        flat: true
        padding: 0
        leftPadding: 11
        rightPadding: 11
        topPadding: 6
        bottomPadding: 6
        font.pixelSize: 12
        focusPolicy: Qt.NoFocus

        contentItem: Label {
            text: control.text
            color: !control.enabled ? theme.faint
                : control.primary ? theme.accentForeground
                : control.danger ? theme.danger : theme.text
            font.family: control.font.family
            font.pixelSize: control.font.pixelSize
            font.weight: control.bold || control.primary ? Font.DemiBold : Font.Normal
            font.italic: control.italic
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: control.primary && control.enabled
                ? Qt.darker(theme.accent, control.down ? 1.2 : control.hovered ? 1.08 : 1)
                : control.down || control.hovered ? theme.hover : theme.raised
            border.width: 1
            border.color: control.danger ? theme.mix(theme.dangerBackground, theme.danger, 0.55) : theme.border
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        ToolTip.visible: hovered && control.tip !== ""
        ToolTip.text: control.tip
        ToolTip.delay: 500
    }
}
