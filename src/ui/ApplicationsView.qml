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
        if (appList.count === 0) return
        var next = Math.max(0, Math.min(appList.count - 1, appList.currentIndex + delta))
        appList.currentIndex = next
        controller.selectApplicationById(controller.applicationModel.idAt(next))
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Left pane: search, filters, and application list.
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
                    objectName: "appSearchField"
                    Layout.fillWidth: true
                    placeholderText: qsTr("Search applications…")
                    text: controller.applicationModel.searchText
                    onTextChanged: controller.applicationModel.searchText = text
                    Keys.onEscapePressed: root.clearOrBlurSearch()
                }

                // Source filter chips (Flow wraps cleanly in verbose locales like Danish & Arabic)
                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { value: 0, label: qsTr("All") },
                            { value: 1, label: qsTr("Native") },
                            { value: 2, label: qsTr("AUR") },
                            { value: 3, label: qsTr("Web Apps") }
                        ]
                        delegate: Rectangle {
                            id: chipRect
                            required property var modelData
                            readonly property bool selected: controller.applicationModel.sourceFilter === modelData.value
                            width: chipLabel.implicitWidth + 18
                            height: 28
                            radius: Math.min(4, theme.radius)
                            color: selected
                                ? theme.accent
                                : (chipMouse.containsMouse ? (theme.colors.selection || "transparent") : "transparent")
                            border.color: selected ? theme.accent : (theme.colors.selection || theme.foreground)
                            border.width: selected ? 0 : 1

                            Label {
                                id: chipLabel
                                anchors.centerIn: parent
                                text: chipRect.modelData.label
                                font.pixelSize: 12
                                font.bold: chipRect.selected
                                color: chipRect.selected ? theme.accentForeground : theme.foreground
                            }

                            MouseArea {
                                id: chipMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    controller.applicationModel.sourceFilter = chipRect.modelData.value
                                    if (controller.applicationModel.count > 0) {
                                        appList.currentIndex = 0
                                        controller.selectApplicationById(controller.applicationModel.idAt(0))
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
                        text: qsTr("%Ln applications", "", controller.applicationModel.count)
                    }

                    Button {
                        id: sortButton
                        Layout.preferredHeight: 26
                        text: controller.applicationModel.sortBy === 0 ? qsTr("Sort: Name") : qsTr("Sort: Size")
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: controller.applicationModel.sortBy = (controller.applicationModel.sortBy === 0 ? 1 : 0)
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: sortButton.hovered ? (theme.colors.selection || "transparent") : "transparent"
                        }
                        contentItem: Label {
                            text: sortButton.text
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
                        id: appList
                        objectName: "applicationsList"
                        anchors.fill: parent
                        clip: true
                        spacing: 2
                        model: controller.applicationModel
                        ScrollBar.vertical: ScrollBar {}

                        delegate: Rectangle {
                            required property int index
                            required property string appId
                            required property string name
                            required property string formattedSize
                            required property int sourceKind
                            required property bool hasUpdate

                            width: ListView.view.width
                            height: 48
                            radius: Math.min(4, theme.radius)
                            color: controller.selectedApp.id === appId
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
                                        font.bold: controller.selectedApp.id === appId
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        font.pixelSize: 11
                                        color: theme.colors.dark_foreground || theme.foreground
                                        elide: Text.ElideRight
                                        text: sourceKind === 2
                                            ? qsTr("Web App")
                                            : (sourceKind === 1 ? qsTr("AUR") : (sourceKind === 0 ? qsTr("Official") : qsTr("Local")))
                                    }
                                }

                                Rectangle {
                                    visible: hasUpdate
                                    Layout.preferredWidth: 8
                                    Layout.preferredHeight: 8
                                    radius: 4
                                    color: theme.accent
                                }

                                Label {
                                    visible: formattedSize.length > 0
                                    font.pixelSize: 11
                                    color: theme.colors.dark_foreground || theme.foreground
                                    text: formattedSize
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    appList.currentIndex = index
                                    controller.selectApplicationById(appId)
                                }
                            }
                        }
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: appList.count === 0 && !controller.isLoading
                        text: qsTr("No matching applications")
                        color: theme.colors.dark_foreground || theme.foreground
                    }

                    BusyIndicator {
                        anchors.centerIn: parent
                        running: controller.isLoading && appList.count === 0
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

        // Right pane: application details
        ItemDetailPane {
            Layout.fillWidth: true
            Layout.fillHeight: true
            isAppMode: true
            itemData: controller.selectedApp
            busy: controller.isMutating || controller.isAnalyzingRemoval
            onOpenRequested: controller.openSelectedApp()
            onCheckUpdateRequested: controller.checkSelectedUpdate()
            onUpdatePackageRequested: controller.updateSelectedAurPackage()
            onUninstallRequested: controller.requestUninstallSelected()
        }
    }
}
