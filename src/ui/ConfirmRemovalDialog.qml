import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: dialog
    objectName: "confirmRemovalDialog"
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    padding: 24

    property bool rightToLeft: false
    readonly property var plan: controller.pendingRemovalPlan
    readonly property bool isBlocked: !!plan.blocked
    readonly property color dangerColor: theme.colors.red || "#c62828"
    readonly property color dangerForeground: (0.299 * dangerColor.r + 0.587 * dangerColor.g + 0.114 * dangerColor.b) > 0.55 ? "#111111" : "#ffffff"

    visible: controller.removalDialogOpen
    onClosed: {
        if (controller.removalDialogOpen) {
            controller.cancelRemovalDialog()
        }
    }

    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection || theme.foreground
        border.width: 1
        radius: theme.radius
    }

    Item {
        implicitWidth: 460
        implicitHeight: dialogContent.implicitHeight
        LayoutMirroring.enabled: dialog.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            id: dialogContent
            anchors.fill: parent
            spacing: 14

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            font.pixelSize: 20
            font.bold: true
            wrapMode: Text.Wrap
            text: dialog.isBlocked
                ? qsTr("Cannot Uninstall %1").arg(dialog.plan.displayName || dialog.plan.targetName || "")
                : qsTr("Uninstall %1?").arg(dialog.plan.displayName || dialog.plan.targetName || "")
        }

        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            visible: Boolean(dialog.plan.targetName && dialog.plan.displayName && dialog.plan.displayName !== dialog.plan.targetName)
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.foreground
            text: qsTr("Package: %1").arg(dialog.plan.targetName || "")
        }

        // Blocked dependency explanation
        Label {
            Layout.fillWidth: true
            visible: dialog.isBlocked
            wrapMode: Text.Wrap
            color: theme.colors.red || "#ef5350"
            text: dialog.plan.blockReason || ""
        }

        Label {
            Layout.fillWidth: true
            visible: Boolean(dialog.isBlocked && dialog.plan.reverseDependencies && dialog.plan.reverseDependencies.length > 0)
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.foreground
            text: qsTr("Required by: %1").arg(dialog.plan.reverseDependencies ? dialog.plan.reverseDependencies.join(", ") : "")
        }

        // Safe removal summary
        Label {
            Layout.fillWidth: true
            visible: Boolean(!dialog.isBlocked && dialog.plan.formattedReclaimedSize)
            wrapMode: Text.Wrap
            text: qsTr("Disk space to be freed: %1").arg(dialog.plan.formattedReclaimedSize || "")
        }

        Label {
            Layout.fillWidth: true
            visible: Boolean(!dialog.isBlocked && dialog.plan.packagesToRemove && dialog.plan.packagesToRemove.length > 0)
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.foreground
            text: qsTr("Packages to remove: %1").arg(dialog.plan.packagesToRemove ? dialog.plan.packagesToRemove.join(", ") : "")
        }

        Label {
            Layout.fillWidth: true
            visible: Boolean(!dialog.isBlocked && dialog.plan.warnings && dialog.plan.warnings.length > 0)
            wrapMode: Text.Wrap
            font.pixelSize: 12
            color: theme.colors.yellow || theme.accent
            text: dialog.plan.warnings ? dialog.plan.warnings.join("\n") : ""
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Item { Layout.fillWidth: true }

            Button {
                id: cancelBtn
                objectName: "cancelRemovalButton"
                text: dialog.isBlocked ? qsTr("Close") : qsTr("Cancel")
                Material.roundedScale: theme.radius
                onClicked: controller.cancelRemovalDialog()
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: cancelBtn.hovered ? (theme.colors.selection || "transparent") : "transparent"
                    border.color: theme.colors.selection || theme.foreground
                    border.width: 1
                }
                contentItem: Label {
                    text: cancelBtn.text
                    color: theme.foreground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 14
                    rightPadding: 14
                }
            }

            Button {
                id: confirmBtn
                objectName: "confirmRemovalButton"
                visible: !dialog.isBlocked
                text: qsTr("Uninstall")
                Material.roundedScale: theme.radius
                onClicked: controller.confirmRemoval()
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: dialog.dangerColor
                    opacity: confirmBtn.hovered ? 0.9 : 1.0
                }
                contentItem: Label {
                    text: confirmBtn.text
                    color: dialog.dangerForeground
                    font.bold: true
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
