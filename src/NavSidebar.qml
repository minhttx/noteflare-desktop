import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Format.js" as Format

// The navigation rail, modelled on Omamail: the shelves and the app menu live
// at the edge, the hashtags used by the notes fill the space between them, and
// the whole rail folds down to a strip of icons. In a phone-sized window the
// strip stays in place and the open rail floats over the list.
Rectangle {
    id: root
    objectName: "navSidebar"
    color: theme.panel

    property bool collapsed: false
    // Floating rails sit over the content instead of taking layout space, so
    // choosing a shelf closes them again.
    property bool floating: false
    implicitWidth: collapsed ? 56 : 236
    readonly property bool rtl: Qt.application.layoutDirection === Qt.RightToLeft

    signal syncRequested()
    signal lockRequested()
    signal changeServerRequested()
    signal shortcutsRequested()
    signal quitRequested()

    readonly property var filters: [
        { key: "notes", label: qsTr("Notes"), icon: "notes" },
        { key: "archive", label: qsTr("Archive"), icon: "archive" },
        { key: "trash", label: qsTr("Trash"), icon: "trash" }
    ]

    function toggleTag(name) {
        if (backend.search.trim().toLocaleLowerCase() === name.toLocaleLowerCase())
            backend.setSearch("")
        else
            backend.setSearch(name)
    }
    function timeText(ms) {
        return Format.dateTime(ms, translator.language)
    }
    function closeAfterAction() {
        if (floating)
            collapsed = true
    }

    Behavior on implicitWidth {
        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
    }

    // A hairline against the board, like the edge of Omamail's rail.
    Rectangle {
        width: 1
        height: parent.height
        anchors.right: parent.right
        color: theme.border
    }

    // A floating rail needs an edge of its own so the list behind it stays
    // readable as a background rather than part of the rail.
    Rectangle {
        visible: root.floating && !root.collapsed
        anchors.left: parent.right
        width: 10
        height: parent.height
        color: "#33000000"
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: root.collapsed ? 8 : 13
        anchors.rightMargin: root.collapsed ? 8 : 13
        anchors.topMargin: 15
        anchors.bottomMargin: 13
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            spacing: root.collapsed ? 6 : 8

            // The folded rail is only the toggle and the icons; the mark and
            // the name return when it opens.
            Rectangle {
                visible: !root.collapsed
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                radius: Math.min(7, theme.radius + 4)
                color: theme.accent
                Text {
                    anchors.centerIn: parent
                    text: "N"
                    color: theme.accentForeground
                    font.pixelSize: 14
                    font.weight: Font.Bold
                }
            }
            Label {
                visible: !root.collapsed
                Layout.fillWidth: true
                text: qsTr("NoteFlare")
                color: theme.text
                font.pixelSize: 18
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Item {
                visible: root.collapsed
                Layout.fillWidth: true
            }
            Button {
                id: collapseButton
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                flat: true
                leftPadding: 0
                rightPadding: 0
                topPadding: 0
                bottomPadding: 0
                leftInset: 0
                rightInset: 0
                topInset: 0
                bottomInset: 0
                text: "☰"
                onClicked: root.collapsed = !root.collapsed
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                ToolTip.visible: hovered
                ToolTip.delay: 300
                ToolTip.text: root.collapsed ? qsTr("Expand sidebar") : qsTr("Collapse sidebar")
                contentItem: Label {
                    text: collapseButton.text
                    color: collapseButton.hovered ? theme.text : theme.muted
                    font.pixelSize: 16
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: collapseButton.down || collapseButton.hovered ? theme.hover
                                                                         : "transparent"
                }
            }
            Item {
                visible: root.collapsed
                Layout.fillWidth: true
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.topMargin: 2
            Layout.bottomMargin: 8
            visible: !root.collapsed && text !== ""
            text: backend.account
            color: theme.faint
            font.pixelSize: 11
            elide: Text.ElideRight
        }

        Repeater {
            model: root.filters
            delegate: NavItem {
                required property var modelData
                compact: root.collapsed
                icon: modelData.icon
                label: modelData.label
                active: backend.filter === modelData.key
                onTapped: {
                    backend.setFilter(modelData.key)
                    root.closeAfterAction()
                }
            }
        }

        NavItem {
            id: menuItem
            compact: root.collapsed
            icon: "menu"
            label: qsTr("Menu")
            onTapped: navMenu.open()

            Menu {
                id: navMenu
                objectName: "navMenu"
                x: root.collapsed ? (root.rtl ? -(navMenu.width + 4) : menuItem.width + 4) : 0
                y: root.collapsed ? 0 : menuItem.height + 4
                width: 200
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
                    onTriggered: {
                        root.syncRequested()
                        root.closeAfterAction()
                    }
                }
                ThemedMenuItem {
                    text: qsTr("Lock")
                    onTriggered: {
                        root.lockRequested()
                        root.closeAfterAction()
                    }
                }
                ThemedMenuItem {
                    text: qsTr("Change server")
                    onTriggered: {
                        root.changeServerRequested()
                        root.closeAfterAction()
                    }
                }
                MenuSeparator {}
                ThemedMenuItem {
                    text: qsTr("Keyboard shortcuts")
                    onTriggered: {
                        root.shortcutsRequested()
                        root.closeAfterAction()
                    }
                }
                ThemedMenuItem {
                    text: qsTr("Quit")
                    onTriggered: {
                        root.quitRequested()
                        root.closeAfterAction()
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 10
            Layout.bottomMargin: 6
            visible: !root.collapsed
            color: theme.border
        }

        Label {
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.bottomMargin: 2
            visible: !root.collapsed
            text: qsTr("HASHTAGS")
            color: theme.faint
            font.pixelSize: 10
            font.weight: Font.DemiBold
            font.letterSpacing: 1
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !root.collapsed

            ListView {
                id: tagList
                anchors.fill: parent
                clip: true
                spacing: 1
                model: backend.hashtags
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                delegate: Rectangle {
                    id: tagDelegate
                    required property var modelData
                    readonly property bool active:
                        backend.search.trim().toLocaleLowerCase()
                        === modelData.name.toLocaleLowerCase()

                    width: tagList.width
                    height: 29
                    radius: Math.min(4, theme.radius)
                    color: active
                        ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                        : tagHover.hovered ? theme.hover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 6

                        Label {
                            text: "#"
                            color: tagDelegate.active ? theme.accent : theme.faint
                            font.pixelSize: 12
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData.name
                            color: tagDelegate.active ? theme.accent : theme.text
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Label {
                            text: modelData.count
                            color: theme.faint
                            font.pixelSize: 10
                        }
                    }
                    HoverHandler { id: tagHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        onTapped: {
                            root.toggleTag(modelData.name)
                            root.closeAfterAction()
                        }
                    }
                }
            }

            Label {
                anchors.top: parent.top
                anchors.topMargin: 7
                anchors.left: parent.left
                anchors.right: parent.right
                visible: backend.hashtags.length === 0
                text: qsTr("No hashtags yet")
                color: theme.faint
                font.pixelSize: 11
                elide: Text.ElideRight
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.collapsed
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 6
            Layout.bottomMargin: 4
            visible: !root.collapsed
            color: theme.border
        }

        Label {
            Layout.fillWidth: true
            Layout.topMargin: 6
            visible: !root.collapsed && backend.lastSync > 0
            text: qsTr("Synced %1").arg(root.timeText(backend.lastSync))
            color: theme.faint
            font.pixelSize: 10
            elide: Text.ElideRight
        }
    }

    // A rail entry: an icon chip when folded, the icon and label when open.
    // Every entry is the same height, so the rail keeps its rhythm.
    component NavItem: Rectangle {
        id: item
        property string icon
        property string label
        property bool active: false
        property bool compact: false
        signal tapped()

        Layout.fillWidth: true
        Layout.preferredHeight: 35
        radius: Math.min(6, theme.radius + 2)
        color: item.active
            ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
            : navHover.hovered ? theme.hover : "transparent"
        border.width: item.active ? 1 : 0
        border.color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.40)

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: item.compact ? Math.round((item.width - 22) / 2) : 7
            anchors.rightMargin: item.compact ? Math.round((item.width - 22) / 2) : 7
            spacing: 10

            Rectangle {
                Layout.preferredWidth: 22
                Layout.preferredHeight: 22
                radius: Math.min(6, theme.radius + 2)
                color: item.active ? theme.accent : theme.raised
                AppIcon {
                    anchors.centerIn: parent
                    name: item.icon
                    width: 14
                    height: 14
                    color: item.active ? theme.accentForeground : theme.muted
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !item.compact
                text: item.label
                color: item.active ? theme.accent : theme.text
                font.pixelSize: 13
                font.weight: item.active ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
        }

        HoverHandler { id: navHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: item.tapped() }
        ToolTip.visible: item.compact && navHover.hovered
        ToolTip.delay: 300
        ToolTip.text: item.label
    }
}
