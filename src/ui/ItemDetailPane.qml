import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root

    property bool isAppMode: true
    property var itemData: ({})
    property bool busy: false
    signal openRequested()
    signal checkUpdateRequested()
    signal updatePackageRequested()
    signal uninstallRequested()

    readonly property bool hasSelection: Boolean(itemData && ((isAppMode && !!itemData.id) || (!isAppMode && !!itemData.name)))
    readonly property color dangerColor: theme.colors.red || "#c62828"
    readonly property color dangerForeground: (0.299 * dangerColor.r + 0.587 * dangerColor.g + 0.114 * dangerColor.b) > 0.55 ? "#111111" : "#ffffff"

    function appSourceLabel(kind) {
        if (kind === 0) return qsTr("Official Package")
        if (kind === 1) return qsTr("AUR Package")
        if (kind === 2) return qsTr("Omarchy Web App")
        return qsTr("Local Launcher")
    }

    function pkgRepoLabel(repo) {
        if (repo === 1) return qsTr("AUR")
        if (repo === 2) return qsTr("Local")
        return qsTr("Official")
    }

    function pkgReasonLabel(reason) {
        return reason === 0 ? qsTr("Explicitly installed") : qsTr("Installed as dependency")
    }

    function formatDate(dt) {
        // Bind to translator.language so formatted dates refresh on live locale switches.
        void translator.language
        if (!dt) return ""
        var parsed = new Date(dt)
        if (isNaN(parsed.getTime())) return ""
        return parsed.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
    }

    function singleUpdateStatusText() {
        if (controller.singleUpdateStatus === "up_to_date") return qsTr("Up to date")
        if (controller.singleUpdateStatus === "update_available") return qsTr("Update available: %1").arg(controller.singleUpdateTargetVersion || "")
        if (controller.singleUpdateStatus === "not_in_repository") return qsTr("Not found in AUR (installed locally)")
        if (controller.singleUpdateStatus === "not_managed") return qsTr("Managed outside pacman and AUR")
        if (controller.singleUpdateStatus === "failed") return controller.singleUpdateMessage || qsTr("Update check failed")
        return ""
    }

    // Empty detail pane message when nothing is selected.
    Label {
        anchors.centerIn: parent
        visible: !root.hasSelection
        text: root.isAppMode ? qsTr("Select an application to inspect") : qsTr("Select a package to inspect")
        color: theme.colors.dark_foreground || theme.foreground
        opacity: 0.75
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 28
        visible: root.hasSelection
        contentWidth: width
        contentHeight: detailColumn.implicitHeight
        clip: true
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: detailColumn
            width: parent.width
            spacing: 14

            // Title & badges
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    objectName: root.isAppMode ? "appDetailTitle" : "pkgDetailTitle"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.hasSelection ? (root.itemData.name || "") : ""
                    font.pixelSize: 26
                    font.bold: true
                    wrapMode: Text.Wrap
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle {
                        height: 24
                        width: badgeLabel.implicitWidth + 16
                        radius: Math.min(4, theme.radius)
                        color: theme.colors.selection || theme.colors.lighter_background || theme.background

                        Label {
                            id: badgeLabel
                            anchors.centerIn: parent
                            font.pixelSize: 12
                            text: root.isAppMode
                                ? root.appSourceLabel(root.itemData.sourceKind)
                                : root.pkgRepoLabel(root.itemData.repository)
                        }
                    }

                    Rectangle {
                        visible: Boolean(!root.isAppMode && root.itemData.isOrphan)
                        height: 24
                        width: orphanLabel.implicitWidth + 16
                        radius: Math.min(4, theme.radius)
                        color: theme.colors.yellow || theme.accent

                        Label {
                            id: orphanLabel
                            anchors.centerIn: parent
                            font.pixelSize: 12
                            text: qsTr("Orphan")
                            color: theme.accentForeground
                        }
                    }

                    Rectangle {
                        visible: Boolean(root.itemData.hasUpdate)
                        height: 24
                        width: updateBadgeLabel.implicitWidth + 16
                        radius: Math.min(4, theme.radius)
                        color: theme.accent

                        Label {
                            id: updateBadgeLabel
                            anchors.centerIn: parent
                            font.pixelSize: 12
                            font.bold: true
                            text: qsTr("Update: %1").arg(root.itemData.availableVersion || "")
                            color: theme.accentForeground
                        }
                    }
                }
            }

            // Action bar: Open (apps only), Check Update, Update Package (AUR updates), Uninstall
            Flow {
                Layout.fillWidth: true
                spacing: 8

                Button {
                    id: openButton
                    objectName: "appOpenButton"
                    visible: root.isAppMode
                    text: qsTr("Open")
                    enabled: root.hasSelection && Boolean(root.itemData.desktopFilePath)
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: root.openRequested()
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: openButton.enabled ? theme.accent : (theme.colors.selection || theme.background)
                        opacity: openButton.enabled ? (openButton.hovered ? 0.9 : 1.0) : 0.45
                    }
                    contentItem: Label {
                        text: openButton.text
                        font.bold: true
                        color: openButton.enabled ? theme.accentForeground : theme.foreground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 14
                        rightPadding: 14
                    }
                }

                Button {
                    id: checkSingleUpdateButton
                    objectName: root.isAppMode ? "appCheckUpdateButton" : "pkgCheckUpdateButton"
                    visible: Boolean(!root.isAppMode || root.itemData.canCheckUpdate)
                    text: controller.isCheckingSingleUpdate ? qsTr("Checking…") : qsTr("Check Update")
                    enabled: root.hasSelection && !root.busy && !controller.isCheckingSingleUpdate
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: root.checkUpdateRequested()
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: checkSingleUpdateButton.hovered && checkSingleUpdateButton.enabled
                            ? (theme.colors.selection || "transparent")
                            : "transparent"
                        border.color: theme.colors.selection || theme.foreground
                        border.width: 1
                    }
                    contentItem: Label {
                        text: checkSingleUpdateButton.text
                        color: theme.foreground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 12
                        rightPadding: 12
                    }
                }

                Button {
                    id: updatePackageButton
                    objectName: root.isAppMode ? "appUpdatePackageButton" : "pkgUpdatePackageButton"
                    visible: Boolean(root.itemData.isAur && root.itemData.hasUpdate)
                    text: qsTr("Update Package")
                    enabled: root.hasSelection && !root.busy
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: root.updatePackageRequested()
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: updatePackageButton.enabled ? theme.accent : (theme.colors.selection || theme.background)
                        opacity: updatePackageButton.enabled ? (updatePackageButton.hovered ? 0.9 : 1.0) : 0.45
                    }
                    contentItem: Label {
                        text: updatePackageButton.text
                        font.bold: true
                        color: updatePackageButton.enabled ? theme.accentForeground : theme.foreground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 14
                        rightPadding: 14
                    }
                }

                Button {
                    id: uninstallButton
                    objectName: root.isAppMode ? "appUninstallButton" : "pkgUninstallButton"
                    text: qsTr("Uninstall")
                    enabled: root.hasSelection && !root.busy && (!root.isAppMode || Boolean(root.itemData.canUninstall))
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: root.uninstallRequested()
                    background: Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: uninstallButton.enabled
                            ? root.dangerColor
                            : (theme.colors.selection || theme.background)
                        opacity: uninstallButton.enabled ? (uninstallButton.hovered ? 0.9 : 1.0) : 0.45
                    }
                    contentItem: Label {
                        text: uninstallButton.text
                        font.bold: true
                        color: uninstallButton.enabled ? root.dangerForeground : theme.foreground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 14
                        rightPadding: 14
                    }
                }
            }

            // Inline single-item update check feedback
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: controller.isCheckingSingleUpdate || controller.singleUpdateStatus.length > 0

                BusyIndicator {
                    visible: controller.isCheckingSingleUpdate
                    running: controller.isCheckingSingleUpdate
                    Layout.preferredWidth: 16
                    Layout.preferredHeight: 16
                }

                Label {
                    objectName: "singleUpdateStatusLabel"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    font.bold: controller.singleUpdateStatus === "up_to_date" || controller.singleUpdateStatus === "update_available"
                    color: controller.singleUpdateStatus === "up_to_date"
                        ? (theme.colors.green || "#4caf50")
                        : (controller.singleUpdateStatus === "update_available"
                            ? theme.accent
                            : (controller.singleUpdateStatus === "failed"
                                ? (theme.colors.red || "#ef5350")
                                : (theme.colors.dark_foreground || theme.foreground)))
                    text: controller.isCheckingSingleUpdate
                        ? qsTr("Checking for updates…")
                        : root.singleUpdateStatusText()
                }
            }

            // Description / Comment
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                visible: text.length > 0
                text: root.isAppMode
                    ? (root.itemData.comment || root.itemData.genericName || "")
                    : (root.itemData.description || "")
                wrapMode: Text.Wrap
                color: theme.colors.dark_foreground || theme.foreground
                font.pixelSize: 14
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                visible: Boolean(root.isAppMode && root.hasSelection && !root.itemData.canUninstall)
                text: qsTr("This local launcher is not managed by pacman or Omarchy web apps.")
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: theme.colors.yellow || theme.accent
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.selection || theme.foreground
                opacity: 0.35
            }

            // Metadata grid
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 20
                rowSpacing: 10

                // Version
                Label {
                    visible: Boolean(root.itemData.version)
                    text: qsTr("Version")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(root.itemData.version)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.version || ""
                    wrapMode: Text.Wrap
                }

                // Owning Package (App mode)
                Label {
                    visible: Boolean(root.isAppMode && root.itemData.owningPackage)
                    text: qsTr("Package")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(root.isAppMode && root.itemData.owningPackage)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.owningPackage || ""
                    wrapMode: Text.Wrap
                }

                // Install Reason (Package mode)
                Label {
                    visible: Boolean(!root.isAppMode && root.hasSelection)
                    text: qsTr("Install Reason")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(!root.isAppMode && root.hasSelection)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.pkgReasonLabel(root.itemData.installReason)
                    wrapMode: Text.Wrap
                }

                // Installed Size
                Label {
                    visible: Boolean(root.itemData.formattedSize)
                    text: qsTr("Installed Size")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(root.itemData.formattedSize)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.formattedSize || ""
                }

                // Install Date
                Label {
                    visible: root.formatDate(root.itemData.installDate).length > 0
                    text: qsTr("Installed On")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: root.formatDate(root.itemData.installDate).length > 0
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.formatDate(root.itemData.installDate)
                }

                // Desktop Launcher (App mode)
                Label {
                    visible: Boolean(root.isAppMode && root.itemData.desktopFilePath)
                    text: qsTr("Launcher")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(root.isAppMode && root.itemData.desktopFilePath)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.desktopFilePath || ""
                    wrapMode: Text.WrapAnywhere
                    font.pixelSize: 12
                }

                // Categories (App mode)
                Label {
                    visible: Boolean(root.isAppMode && root.itemData.categories && root.itemData.categories.length > 0)
                    text: qsTr("Categories")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(root.isAppMode && root.itemData.categories && root.itemData.categories.length > 0)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.categories ? root.itemData.categories.join(", ") : ""
                    wrapMode: Text.Wrap
                }

                // URL (Package mode)
                Label {
                    visible: Boolean(!root.isAppMode && root.itemData.url)
                    text: qsTr("Website")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                }
                Label {
                    visible: Boolean(!root.isAppMode && root.itemData.url)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.url || ""
                    wrapMode: Text.WrapAnywhere
                    font.pixelSize: 12
                }

                // Required By (Package mode)
                Label {
                    visible: Boolean(!root.isAppMode && root.itemData.requiredBy && root.itemData.requiredBy.length > 0)
                    text: qsTr("Required By")
                    color: theme.colors.dark_foreground || theme.foreground
                    font.bold: true
                    Layout.alignment: Qt.AlignTop
                }
                Label {
                    visible: Boolean(!root.isAppMode && root.itemData.requiredBy && root.itemData.requiredBy.length > 0)
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: root.itemData.requiredBy ? root.itemData.requiredBy.join(", ") : ""
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
