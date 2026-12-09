import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: dialog
    objectName: "operationLogDialog"
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    closePolicy: controller.isMutating ? Popup.NoAutoClose : Popup.CloseOnEscape
    padding: 24

    property bool rightToLeft: false

    readonly property string displayLabel: controller.operationDisplayName || controller.operationTarget || ""
    readonly property color statusAccent: controller.operationStatus === "succeeded"
        ? (theme.colors.green || "#2e7d32")
        : (controller.operationStatus === "cancelled"
            ? (theme.colors.yellow || theme.accent)
            : (controller.operationStatus === "failed"
                ? (theme.colors.red || "#c62828")
                : theme.accent))
    readonly property color statusForeground: (0.299 * statusAccent.r + 0.587 * statusAccent.g + 0.114 * statusAccent.b) > 0.55
        ? "#111111"
        : "#ffffff"

    visible: controller.operationDialogOpen
    onClosed: {
        if (controller.operationDialogOpen && !controller.isMutating) {
            controller.closeOperationDialog()
        }
    }

    function headingText() {
        if (controller.operationKind === "update") {
            if (controller.operationStatus === "running") return qsTr("Updating System & AUR Packages…")
            if (controller.operationStatus === "succeeded") return qsTr("System & AUR Update Complete")
            if (controller.operationStatus === "cancelled") return qsTr("Update Cancelled")
            return qsTr("Update Failed")
        }
        if (controller.operationKind === "update_aur") {
            if (controller.operationStatus === "running") return qsTr("Updating %1…").arg(dialog.displayLabel)
            if (controller.operationStatus === "succeeded") return qsTr("Successfully Updated %1").arg(dialog.displayLabel)
            if (controller.operationStatus === "cancelled") return qsTr("Update Cancelled")
            return qsTr("Failed to Update %1").arg(dialog.displayLabel)
        }
        if (controller.operationStatus === "running") return qsTr("Uninstalling %1…").arg(dialog.displayLabel)
        if (controller.operationStatus === "succeeded") return qsTr("Successfully Uninstalled %1").arg(dialog.displayLabel)
        if (controller.operationStatus === "cancelled") return qsTr("Uninstall Cancelled")
        return qsTr("Failed to Uninstall %1").arg(dialog.displayLabel)
    }

    function subtitleText() {
        if (controller.operationStatus === "running") {
            if (controller.operationKind === "remove" && controller.operationTarget && controller.operationTarget !== dialog.displayLabel) {
                return qsTr("Removing package %1…").arg(controller.operationTarget)
            }
            return ""
        }
        if (controller.operationStatus === "succeeded") {
            if (controller.operationKind === "remove") {
                if (controller.operationReclaimedSize.length > 0) {
                    return qsTr("Removed from your system (%1 freed).").arg(controller.operationReclaimedSize)
                }
                return qsTr("Removed from your system.")
            }
            if (controller.operationKind === "update_aur") {
                return qsTr("%1 is now up to date.").arg(dialog.displayLabel)
            }
            return qsTr("All system and AUR packages are now up to date.")
        }
        if (controller.operationStatus === "cancelled") {
            return qsTr("No changes were made to your system.")
        }
        if (controller.operationKind === "remove") {
            return controller.operationError.length > 0
                ? qsTr("%1 is still installed. %2").arg(dialog.displayLabel, controller.operationError)
                : qsTr("%1 is still installed.").arg(dialog.displayLabel)
        }
        return controller.operationError
    }

    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection || theme.foreground
        border.width: 1
        radius: theme.radius
    }

    Item {
        implicitWidth: 560
        implicitHeight: opContent.implicitHeight
        LayoutMirroring.enabled: dialog.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            id: opContent
            anchors.fill: parent
            spacing: 12

            // Color-coded status card so the outcome is unmistakable at a glance.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: statusCardRow.implicitHeight + 24
                radius: Math.min(4, theme.radius)
                color: controller.isMutating
                    ? (theme.colors.lighter_background || theme.background)
                    : dialog.statusAccent
                border.color: dialog.statusAccent
                border.width: controller.isMutating ? 1 : 0

                RowLayout {
                    id: statusCardRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    BusyIndicator {
                        visible: controller.isMutating
                        running: controller.isMutating
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Label {
                            objectName: "operationHeading"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            font.pixelSize: 17
                            font.bold: true
                            wrapMode: Text.Wrap
                            color: controller.isMutating ? theme.foreground : dialog.statusForeground
                            text: dialog.headingText()
                        }

                        Label {
                            objectName: "operationSubtitle"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            visible: text.length > 0
                            font.pixelSize: 13
                            wrapMode: Text.Wrap
                            color: controller.isMutating
                                ? (theme.colors.dark_foreground || theme.foreground)
                                : dialog.statusForeground
                            text: dialog.subtitleText()
                        }
                    }
                }
            }

            // Raw pacman / yay output log (always visible below the status card).
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 250
                radius: Math.min(4, theme.radius)
                color: theme.colors.lighter_background || theme.background
                border.color: theme.colors.selection || theme.foreground
                border.width: 1

                Flickable {
                    id: logFlickable
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    contentWidth: width
                    contentHeight: logText.implicitHeight
                    ScrollBar.vertical: ScrollBar {}

                    TextEdit {
                        id: logText
                        width: logFlickable.width
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        color: theme.foreground
                        font.family: "monospace"
                        font.pixelSize: 12
                        text: controller.operationLog.length > 0
                            ? controller.operationLog
                            : qsTr("Waiting for command output…")
                        onTextChanged: {
                            if (logFlickable.contentHeight > logFlickable.height) {
                                logFlickable.contentY = logFlickable.contentHeight - logFlickable.height
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Button {
                    id: terminalFallbackBtn
                    objectName: "openTerminalFallbackButton"
                    visible: controller.requiresTerminalFallback && !controller.isMutating
                    text: qsTr("Open in Terminal")
                    Material.roundedScale: theme.radius
                    onClicked: controller.openTerminalFallback()
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: theme.accent
                        opacity: terminalFallbackBtn.hovered ? 0.9 : 1.0
                    }
                    contentItem: Label {
                        text: terminalFallbackBtn.text
                        color: theme.accentForeground
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 14
                        rightPadding: 14
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    id: closeLogBtn
                    objectName: "closeOperationButton"
                    enabled: !controller.isMutating
                    text: qsTr("Close")
                    Material.roundedScale: theme.radius
                    onClicked: controller.closeOperationDialog()
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: closeLogBtn.hovered && closeLogBtn.enabled
                            ? (theme.colors.selection || "transparent")
                            : "transparent"
                        border.color: theme.colors.selection || theme.foreground
                        border.width: 1
                        opacity: closeLogBtn.enabled ? 1.0 : 0.45
                    }
                    contentItem: Label {
                        text: closeLogBtn.text
                        color: theme.foreground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 14
                        rightPadding: 14
                    }
                }
            }
        }
    }
}
