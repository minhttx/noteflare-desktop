import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Both sides of a conflicting save. The app merges what it can on its own;
// this is only for a line both devices changed.
Rectangle {
    id: root
    anchors.fill: parent
    color: "#cc000000"
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    property string mineTitle: ""
    property string mineBody: ""
    property string theirsTitle: ""
    property string theirsBody: ""
    signal resolved(string choice)
    signal dismissed()

    onVisibleChanged: if (visible) Qt.callLater(function() { mineButton.forceActiveFocus() })

    MouseArea {
        anchors.fill: parent
        onClicked: root.dismissed()
    }

    DialogPanel {
        anchors.centerIn: parent
        width: Math.min(root.width - 64, 940)
        height: Math.min(root.height - 64, 660)

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: qsTr("This note changed on another device")
                color: theme.text
                font.pixelSize: 17
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Both copies changed the same lines, so they couldn't be combined automatically. Choose the version to keep.")
                color: theme.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 6

                    Label {
                        text: qsTr("This device")
                        color: theme.accent
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: root.mineTitle !== "" ? root.mineTitle : qsTr("Untitled")
                        color: theme.text
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        padding: 10
                        background: Rectangle {
                            color: theme.background
                            radius: Math.min(4, theme.radius)
                            border.width: 1
                            border.color: theme.border
                        }
                        ScrollBar.vertical.policy: ScrollBar.AsNeeded

                        TextArea {
                            width: parent.width
                            readOnly: true
                            text: root.mineBody
                            color: theme.text
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            font.pixelSize: 12
                            background: Item {}
                            padding: 0
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 6

                    Label {
                        text: qsTr("On the server")
                        color: theme.muted
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Label {
                        Layout.fillWidth: true
                        text: root.theirsTitle !== "" ? root.theirsTitle : qsTr("Untitled")
                        color: theme.text
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        padding: 10
                        background: Rectangle {
                            color: theme.background
                            radius: Math.min(4, theme.radius)
                            border.width: 1
                            border.color: theme.border
                        }
                        ScrollBar.vertical.policy: ScrollBar.AsNeeded

                        TextArea {
                            width: parent.width
                            readOnly: true
                            text: root.theirsBody
                            color: theme.muted
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            font.pixelSize: 12
                            background: Item {}
                            padding: 0
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Item { Layout.fillWidth: true }
                DialogButton {
                    text: qsTr("Cancel")
                    mnemonic: "C"
                    onClicked: root.dismissed()
                }
                DialogButton {
                    text: qsTr("Keep server")
                    mnemonic: "T"
                    onClicked: root.resolved("theirs")
                }
                DialogButton {
                    text: qsTr("Keep both")
                    mnemonic: "B"
                    onClicked: root.resolved("both")
                }
                DialogButton {
                    id: mineButton
                    text: qsTr("Keep mine")
                    mnemonic: "M"
                    primary: true
                    onClicked: root.resolved("mine")
                }
            }
        }
    }
}
