import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1020
    height: 700
    minimumWidth: 740
    minimumHeight: 500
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

    readonly property bool modalOpen: help.opened || controller.removalDialogOpen || controller.operationDialogOpen
    readonly property bool typing: appsView.searchFocused || pkgsView.searchFocused
    readonly property bool bareKeysEnabled: !win.modalOpen && !win.typing

    function activeTabView() {
        return controller.activeTab === 0 ? appsView : pkgsView
    }

    Shortcut { sequence: "1"; enabled: win.bareKeysEnabled; onActivated: controller.setActiveTab(0) }
    Shortcut { sequence: "2"; enabled: win.bareKeysEnabled; onActivated: controller.setActiveTab(1) }
    Shortcut { sequence: "/"; enabled: win.bareKeysEnabled; onActivated: win.activeTabView().focusSearch() }
    Shortcut { sequence: "Up"; enabled: win.bareKeysEnabled; onActivated: win.activeTabView().moveSelection(-1) }
    Shortcut { sequence: "Down"; enabled: win.bareKeysEnabled; onActivated: win.activeTabView().moveSelection(1) }
    Shortcut { sequence: "K"; enabled: win.bareKeysEnabled; onActivated: win.activeTabView().moveSelection(-1) }
    Shortcut { sequence: "J"; enabled: win.bareKeysEnabled; onActivated: win.activeTabView().moveSelection(1) }
    Shortcut { sequence: "Return"; enabled: win.bareKeysEnabled && controller.activeTab === 0; onActivated: controller.openSelectedApp() }
    Shortcut { sequence: "Delete"; enabled: win.bareKeysEnabled; onActivated: controller.requestUninstallSelected() }
    Shortcut { sequence: "Backspace"; enabled: win.bareKeysEnabled; onActivated: controller.requestUninstallSelected() }
    Shortcut { sequence: "U"; enabled: win.bareKeysEnabled; onActivated: controller.checkUpdates() }
    Shortcut { sequence: "R"; enabled: win.bareKeysEnabled; onActivated: controller.refreshCatalog() }
    Shortcut { sequence: "?"; enabled: !win.typing && !controller.removalDialogOpen && !controller.operationDialogOpen; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: win.bareKeysEnabled && !controller.isMutating; onActivated: Qt.quit() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top header: Applications | Packages tabs on the left, Update & Refresh on the right.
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
                            leftPadding: 12
                            rightPadding: 12
                        }
                    }

                    Button {
                        id: packagesTabButton
                        objectName: "packagesTabButton"
                        text: controller.updateCount > 0
                            ? qsTr("Packages (%1)").arg(controller.updateCount)
                            : qsTr("Packages")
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
                            leftPadding: 12
                            rightPadding: 12
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Button {
                        id: checkUpdatesButton
                        objectName: "checkUpdatesButton"
                        text: controller.isCheckingUpdates ? qsTr("Checking…") : qsTr("Check Updates")
                        enabled: !controller.isCheckingUpdates && !controller.isMutating
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.checkUpdates()
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: checkUpdatesButton.hovered && checkUpdatesButton.enabled
                                ? (theme.colors.selection || "transparent")
                                : "transparent"
                            border.color: theme.colors.selection || theme.foreground
                            border.width: 1
                        }
                        contentItem: Label {
                            text: checkUpdatesButton.text
                            font.pixelSize: 13
                            color: theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 10
                            rightPadding: 10
                        }
                    }

                    Button {
                        id: updateAllButton
                        objectName: "updateAllButton"
                        text: controller.updateCount > 0
                            ? qsTr("Update All (%1)").arg(controller.updateCount)
                            : qsTr("Update All")
                        highlighted: controller.updateCount > 0
                        enabled: !controller.isMutating
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.startSystemUpdate()
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: updateAllButton.highlighted
                                ? theme.accent
                                : (updateAllButton.hovered ? (theme.colors.selection || "transparent") : "transparent")
                            border.color: updateAllButton.highlighted ? theme.accent : (theme.colors.selection || theme.foreground)
                            border.width: updateAllButton.highlighted ? 0 : 1
                        }
                        contentItem: Label {
                            text: updateAllButton.text
                            font.pixelSize: 13
                            font.bold: updateAllButton.highlighted
                            color: updateAllButton.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 12
                            rightPadding: 12
                        }
                    }

                    Button {
                        id: refreshButton
                        objectName: "refreshButton"
                        text: qsTr("Refresh")
                        enabled: !controller.isLoading && !controller.isMutating
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.refreshCatalog()
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: refreshButton.hovered && refreshButton.enabled
                                ? (theme.colors.selection || "transparent")
                                : "transparent"
                        }
                        contentItem: Label {
                            text: refreshButton.text
                            font.pixelSize: 13
                            color: theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 8
                            rightPadding: 8
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.selection || theme.foreground
                opacity: 0.4
            }

            // Dismissible error / warning / success banner
            Rectangle {
                id: statusBanner
                objectName: "statusBanner"
                readonly property bool hasError: controller.errorMessage.length > 0
                readonly property bool hasWarning: !hasError && controller.warningMessage.length > 0
                readonly property bool hasSuccess: !hasError && !hasWarning && controller.successMessage.length > 0
                readonly property color bannerColor: hasError
                    ? (theme.colors.red || "#b71c1c")
                    : (hasWarning ? (theme.colors.yellow || theme.accent) : (theme.colors.green || "#2e7d32"))
                readonly property color bannerForeground: (0.299 * bannerColor.r + 0.587 * bannerColor.g + 0.114 * bannerColor.b) > 0.55
                    ? "#111111"
                    : "#ffffff"

                visible: hasError || hasWarning || hasSuccess
                Layout.fillWidth: true
                Layout.preferredHeight: bannerRow.implicitHeight + 16
                color: bannerColor

                RowLayout {
                    id: bannerRow
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12

                    Label {
                        objectName: "statusBannerLabel"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        wrapMode: Text.Wrap
                        font.pixelSize: 13
                        font.bold: statusBanner.hasSuccess
                        color: statusBanner.bannerForeground
                        text: statusBanner.hasError
                            ? controller.errorMessage
                            : (statusBanner.hasWarning ? controller.warningMessage : controller.successMessage)
                    }

                    Button {
                        id: dismissBannerBtn
                        text: qsTr("Dismiss")
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.dismissBanner()
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: "transparent"
                        }
                        contentItem: Label {
                            text: dismissBannerBtn.text
                            font.bold: true
                            color: statusBanner.bannerForeground
                            leftPadding: 8
                            rightPadding: 8
                        }
                    }
                }
            }

            StackLayout {
                id: tabStack
                objectName: "tabStack"
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: controller.activeTab

                ApplicationsView { id: appsView }
                PackagesView { id: pkgsView }
            }
        }
    }

    ConfirmRemovalDialog {
        id: confirmRemovalDialog
        rightToLeft: win.rightToLeft
    }

    OperationLogDialog {
        id: operationLogDialog
        rightToLeft: win.rightToLeft
    }

    ShortcutOverlay {
        id: help
        rightToLeft: win.rightToLeft
    }
}
