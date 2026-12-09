import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: help
    objectName: "help"
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 24

    property bool rightToLeft: false

    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection || theme.foreground
        border.width: 1
        radius: theme.radius
    }

    ColumnLayout {
        spacing: 8
        LayoutMirroring.enabled: help.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            text: qsTr("Keyboard Shortcuts")
            font.pixelSize: 16
            font.bold: true
            bottomPadding: 6
        }

        Repeater {
            model: [
                { keys: "1 / 2", action: qsTr("Switch between Applications and Packages") },
                { keys: "/", action: qsTr("Search current list") },
                { keys: "Up / Down", action: qsTr("Navigate items (also J / K)") },
                { keys: "Return", action: qsTr("Open selected application") },
                { keys: "Delete", action: qsTr("Uninstall selected item") },
                { keys: "U", action: qsTr("Check for updates") },
                { keys: "R", action: qsTr("Refresh installed list") },
                { keys: "?", action: qsTr("Show or hide the shortcuts") },
                { keys: "Q", action: qsTr("Quit") }
            ]
            delegate: RowLayout {
                required property var modelData
                spacing: 24

                Label {
                    Layout.preferredWidth: 84
                    text: modelData.keys
                    color: theme.accent
                    font.bold: true
                }
                Label { text: modelData.action }
            }
        }
    }
}
