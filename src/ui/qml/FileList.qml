import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

QQC2.ScrollView {
    id: view

    signal insertRequested(text: string)

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false
    background: Rectangle {
        color: Kirigami.Theme.backgroundColor
    }

    ListView {
        id: list

        objectName: "files"
        model: repository.files
        clip: true
        activeFocusOnTab: true
        Accessible.name: i18n("Changed files")

        // The list sets its own index when the model changes, so it is only told ours.
        currentIndex: -1
        function follow(): void {
            currentIndex = repository.currentIndex;
        }
        Component.onCompleted: follow()
        Connections {
            target: repository
            function onCurrentIndexChanged(): void {
                list.follow();
            }
        }

        Keys.onUpPressed: repository.currentIndex = Math.max(0, repository.currentIndex - 1)
        Keys.onDownPressed: repository.currentIndex = Math.min(count - 1, repository.currentIndex + 1)
        Keys.onSpacePressed: repository.toggle(repository.currentIndex)

        // Not beside the list: a ScrollView only shows a list that is its only content.
        QQC2.Menu {
            id: menu

            property int index: -1
            property bool staged

            QQC2.MenuItem {
                text: menu.staged ? i18n("Unstage") : i18n("Stage")
                icon.name: menu.staged ? "go-down" : "go-up"
                onTriggered: repository.toggle(menu.index)
            }
            QQC2.MenuItem {
                text: i18n("Discard Changes…")
                icon.name: "edit-undo"
                enabled: !menu.staged && repository.canDiscard(menu.index)
                onTriggered: repository.discardFile(menu.index)
            }
            QQC2.MenuSeparator {}
            QQC2.MenuItem {
                text: i18n("Add Name to Message")
                icon.name: "insert-text"
                onTriggered: view.insertRequested(repository.path(menu.index))
            }
            QQC2.MenuItem {
                text: i18n("Copy Name")
                icon.name: "edit-copy"
                onTriggered: repository.copyText(repository.path(menu.index))
            }
            QQC2.MenuItem {
                text: i18n("Open File")
                icon.name: "document-open"
                onTriggered: repository.openFile(menu.index)
            }
        }

        section.property: "staged"
        section.delegate: Kirigami.ListSectionHeader {
            id: header

            required property string section
            readonly property bool staged: section === "true"

            width: ListView.view.width
            text: staged ? i18n("Staged") : i18n("Unstaged")

            QQC2.ToolButton {
                objectName: header.staged ? "unstageAll" : "stageAll"
                text: header.staged ? i18n("Unstage All") : i18n("Stage All")
                icon.name: header.staged ? "go-down" : "go-up"
                onClicked: header.staged ? repository.unstageAll() : repository.stageAll()
            }
        }

        delegate: QQC2.ItemDelegate {
            id: row

            required property int index
            required property string name
            required property string folder
            required property string oldPath
            required property string kind
            required property string iconName
            required property bool staged

            width: ListView.view.width
            text: name
            highlighted: ListView.isCurrentItem
            Accessible.name: kind + " " + name
            Accessible.description: folder
            onClicked: {
                list.forceActiveFocus();
                repository.currentIndex = index;
            }
            onDoubleClicked: repository.toggle(index)

            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: {
                    repository.currentIndex = row.index;
                    menu.index = row.index;
                    menu.staged = row.staged;
                    menu.popup();
                }
            }

            QQC2.ToolTip.text: oldPath ? kind + ": " + oldPath + " → " + (folder ? folder + "/" : "") + name : kind
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                QQC2.CheckBox {
                    checked: row.staged
                    // The row moves to the other section once git is done.
                    nextCheckState: () => checkState
                    onClicked: repository.toggle(row.index)
                    focusPolicy: Qt.NoFocus
                    Accessible.name: row.staged ? i18n("Unstage") : i18n("Stage")
                }
                Kirigami.Icon {
                    source: row.iconName
                    implicitWidth: Kirigami.Units.iconSizes.small
                    implicitHeight: Kirigami.Units.iconSizes.small
                }
                Kirigami.TitleSubtitle {
                    Layout.fillWidth: true
                    title: row.name
                    subtitle: row.folder
                    selected: row.highlighted
                    elide: Text.ElideMiddle
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 2
            visible: list.count === 0
            icon.name: "vcs-normal"
            text: i18n("No changes")
        }
    }
}
