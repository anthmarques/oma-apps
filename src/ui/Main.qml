import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 960
    height: 680
    minimumWidth: 640
    minimumHeight: 460
    visible: true
    title: "Oma Apps"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    // Qt.application is a QGuiApplication at runtime and exposes layoutDirection,
    // but qmllint types it as non-GUI QQmlApplication.
    // qmllint disable missing-property
    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property
    readonly property bool modalOpen: help.opened

    Shortcut { sequence: "1"; enabled: !win.modalOpen; onActivated: controller.setActiveTab(0) }
    Shortcut { sequence: "2"; enabled: !win.modalOpen; onActivated: controller.setActiveTab(1) }
    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.modalOpen; onActivated: Qt.quit() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top header with the Applications / Packages tab switcher.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                color: theme.colors.lighter_background || theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 8

                    Button {
                        id: applicationsTabButton
                        objectName: "applicationsTabButton"
                        text: qsTr("Applications")
                        highlighted: controller.activeTab === 0
                        flat: controller.activeTab !== 0
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.setActiveTab(0)
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: applicationsTabButton.highlighted
                                ? theme.accent
                                : (applicationsTabButton.hovered ? (theme.colors.selection || "transparent") : "transparent")
                        }
                        contentItem: Label {
                            text: applicationsTabButton.text
                            font: applicationsTabButton.font
                            color: applicationsTabButton.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        id: packagesTabButton
                        objectName: "packagesTabButton"
                        text: qsTr("Packages")
                        highlighted: controller.activeTab === 1
                        flat: controller.activeTab !== 1
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.setActiveTab(1)
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: packagesTabButton.highlighted
                                ? theme.accent
                                : (packagesTabButton.hovered ? (theme.colors.selection || "transparent") : "transparent")
                        }
                        contentItem: Label {
                            text: packagesTabButton.text
                            font: packagesTabButton.font
                            color: packagesTabButton.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Item { Layout.fillWidth: true }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.selection || theme.foreground
                opacity: 0.4
            }

            StackLayout {
                id: tabStack
                objectName: "tabStack"
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: controller.activeTab

                // Applications tab placeholder (populated in Phase 5).
                Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 8

                        Label {
                            objectName: "applicationsHeading"
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Applications")
                            font.pixelSize: 24
                            font.bold: true
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Installed desktop and web applications will appear here.")
                            color: theme.colors.dark_foreground || theme.foreground
                        }
                    }
                }

                // Packages tab placeholder (populated in Phase 5).
                Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 8

                        Label {
                            objectName: "packagesHeading"
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Packages")
                            font.pixelSize: 24
                            font.bold: true
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Installed system packages and pending updates will appear here.")
                            color: theme.colors.dark_foreground || theme.foreground
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "1", action: qsTr("Show Applications tab") },
                    { keys: "2", action: qsTr("Show Packages tab") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 64
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
