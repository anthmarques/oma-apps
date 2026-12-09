import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: root

    readonly property bool searchFocused: searchField.activeFocus

    function focusSearch() {
        searchField.forceActiveFocus()
        searchField.selectAll()
    }

    function clearOrBlurSearch() {
        if (searchField.text.length > 0) {
            searchField.text = ""
        } else {
            searchField.focus = false
        }
    }

    function moveSelection(delta) {
        if (pkgList.count === 0) return
        var next = Math.max(0, Math.min(pkgList.count - 1, pkgList.currentIndex + delta))
        pkgList.currentIndex = next
        controller.selectPackageByName(controller.packageModel.nameAt(next))
    }

    function nextSortLabel(sortBy) {
        if (sortBy === 1) return qsTr("Sort: Size")
        if (sortBy === 2) return qsTr("Sort: Date")
        return qsTr("Sort: Name")
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Left pane: search, scope filters, and package list.
        Rectangle {
            Layout.preferredWidth: 350
            Layout.fillHeight: true
            color: theme.colors.lighter_background || theme.background

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                TextField {
                    id: searchField
                    objectName: "pkgSearchField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search packages…")
                    text: controller.packageModel.searchText
                    onTextChanged: controller.packageModel.searchText = text
                    Keys.onEscapePressed: root.clearOrBlurSearch()
                }

                // Scope filter chips (Flow wraps cleanly in verbose locales like Danish & Arabic)
                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { value: 0, label: qsTr("Explicit") },
                            { value: 1, label: qsTr("Updates") },
                            { value: 2, label: qsTr("AUR") },
                            { value: 3, label: qsTr("Orphans") },
                            { value: 4, label: qsTr("All") }
                        ]
                        delegate: Rectangle {
                            id: scopeRect
                            required property var modelData
                            readonly property bool selected: controller.packageModel.scopeFilter === modelData.value
                            width: scopeLabel.implicitWidth + 16
                            height: 28
                            radius: Math.min(4, theme.radius)
                            color: selected
                                ? theme.accent
                                : (scopeMouse.containsMouse ? (theme.colors.selection || "transparent") : "transparent")
                            border.color: selected ? theme.accent : (theme.colors.selection || theme.foreground)
                            border.width: selected ? 0 : 1

                            Label {
                                id: scopeLabel
                                anchors.centerIn: parent
                                text: scopeRect.modelData.label
                                font.pixelSize: 12
                                font.bold: scopeRect.selected
                                color: scopeRect.selected ? theme.accentForeground : theme.foreground
                            }

                            MouseArea {
                                id: scopeMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    controller.packageModel.scopeFilter = scopeRect.modelData.value
                                    if (controller.packageModel.count > 0) {
                                        pkgList.currentIndex = 0
                                        controller.selectPackageByName(controller.packageModel.nameAt(0))
                                    }
                                }
                            }
                        }
                    }
                }

                // Sort & count row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        Layout.fillWidth: true
                        font.pixelSize: 12
                        color: theme.colors.dark_foreground || theme.foreground
                        text: qsTr("%Ln packages", "", controller.packageModel.count)
                    }

                    Button {
                        id: pkgSortButton
                        Layout.preferredHeight: 26
                        text: root.nextSortLabel(controller.packageModel.sortBy)
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.packageModel.sortBy = (controller.packageModel.sortBy + 1) % 3
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: pkgSortButton.hovered ? (theme.colors.selection || "transparent") : "transparent"
                        }
                        contentItem: Label {
                            text: pkgSortButton.text
                            font.pixelSize: 12
                            color: theme.accent
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 6
                            rightPadding: 6
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ListView {
                        id: pkgList
                        objectName: "packagesList"
                        anchors.fill: parent
                        clip: true
                        spacing: 2
                        model: controller.packageModel
                        ScrollBar.vertical: ScrollBar {}

                        delegate: Rectangle {
                            required property int index
                            required property string name
                            required property string version
                            required property string formattedSize
                            required property bool hasUpdate
                            required property string availableVersion

                            width: ListView.view.width
                            height: 48
                            radius: Math.min(4, theme.radius)
                            color: controller.selectedPackage.name === name
                                ? (theme.colors.selection || theme.accent)
                                : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        Layout.fillWidth: true
                                        text: name
                                        font.bold: controller.selectedPackage.name === name
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        font.pixelSize: 11
                                        color: hasUpdate ? theme.accent : (theme.colors.dark_foreground || theme.foreground)
                                        elide: Text.ElideRight
                                        text: hasUpdate ? (version + " → " + availableVersion) : version
                                    }
                                }

                                Label {
                                    font.pixelSize: 11
                                    color: theme.colors.dark_foreground || theme.foreground
                                    text: formattedSize
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    pkgList.currentIndex = index
                                    controller.selectPackageByName(name)
                                }
                            }
                        }
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: pkgList.count === 0 && !controller.isLoading
                        text: qsTr("No matching packages")
                        color: theme.colors.dark_foreground || theme.foreground
                    }

                    BusyIndicator {
                        anchors.centerIn: parent
                        running: controller.isLoading && pkgList.count === 0
                        visible: running
                    }
                }
            }
        }

        // Vertical divider
        Rectangle {
            Layout.preferredWidth: 1
            Layout.fillHeight: true
            color: theme.colors.selection || theme.foreground
            opacity: 0.35
        }

        // Right pane: package details
        ItemDetailPane {
            Layout.fillWidth: true
            Layout.fillHeight: true
            isAppMode: false
            itemData: controller.selectedPackage
            busy: controller.isMutating || controller.isAnalyzingRemoval
            onCheckUpdateRequested: controller.checkSelectedUpdate()
            onUpdatePackageRequested: controller.updateSelectedAurPackage()
            onUninstallRequested: controller.requestUninstallSelected()
        }
    }
}
