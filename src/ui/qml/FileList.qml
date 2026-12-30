import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

Rectangle {
    id: view

    /// Shows only the staged files, and does not change them
    property bool stagedOnly: false

    signal insertRequested(text: string)

    readonly property alias search: search

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor

    Connections {
        target: repository
        function onRepositoryChanged(): void {
            search.close();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        SearchBar {
            id: search

            fieldName: "fileSearch"
            list: list
            placeholderText: i18n("Filter files…")
        }
        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: list

                objectName: "files"
                model: FileFilter {
                    id: filter

                    sourceModel: repository.files
                    stagedOnly: view.stagedOnly
                    text: search.text
                }
                clip: true
                activeFocusOnTab: true
                Accessible.name: i18n("Changed files")

                // The list sets its own index when the model changes, so it is only told ours.
                currentIndex: -1
                function follow(): void {
                    currentIndex = filter.placeOf(repository.currentIndex);
                }
                Component.onCompleted: follow()
                onCountChanged: follow()
                Connections {
                    target: repository
                    function onCurrentIndexChanged(): void {
                        list.follow();
                    }
                }

                function select(place: int): void {
                    if (count > 0) {
                        repository.currentIndex = filter.rowAt(Math.max(0, Math.min(count - 1, place)));
                    }
                }
                Keys.onUpPressed: select(currentIndex - 1)
                Keys.onDownPressed: select(currentIndex + 1)
                Keys.onSpacePressed: {
                    if (!view.stagedOnly && currentIndex >= 0) {
                        repository.toggle(repository.currentIndex);
                    }
                }

                // Not beside the list: a ScrollView only shows a list that is its only content.
                QQC2.Menu {
                    id: menu

                    property int index: -1
                    property bool staged
                    property bool conflicted: false
                    property bool isSubmodule: false

                    onAboutToShow: {
                        conflicted = repository.isConflicted(index);
                        isSubmodule = repository.isSubmodule(index);
                    }

                    QQC2.MenuItem {
                        text: menu.staged ? i18n("Unstage") : menu.conflicted ? i18n("Mark as Resolved") : i18n("Stage")
                        icon.name: menu.staged ? "value-decrease" : menu.conflicted ? "checkmark" : "value-increase"
                        visible: !view.stagedOnly
                        onTriggered: repository.toggle(menu.index)
                    }
                    QQC2.MenuItem {
                        text: i18n("Discard Changes…")
                        icon.name: "edit-undo"
                        visible: !view.stagedOnly
                        enabled: !menu.staged && repository.canDiscard(menu.index)
                        onTriggered: repository.discardFile(menu.index)
                    }
                    QQC2.MenuItem {
                        text: i18n("Use Version of This Branch…")
                        icon.name: "go-home"
                        visible: menu.conflicted
                        height: visible ? implicitHeight : 0
                        onTriggered: repository.resolve(menu.index, true)
                    }
                    QQC2.MenuItem {
                        text: i18n("Use Incoming Version…")
                        icon.name: "vcs-merge"
                        visible: menu.conflicted
                        height: visible ? implicitHeight : 0
                        onTriggered: repository.resolve(menu.index, false)
                    }
                    QQC2.MenuSeparator {
                        visible: !view.stagedOnly
                    }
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
                        text: menu.isSubmodule ? i18n("Open Submodule") : i18n("Open File")
                        icon.name: menu.isSubmodule ? "folder-git" : "document-open"
                        onTriggered: repository.openFile(menu.index)
                    }
                }

                section.property: view.stagedOnly ? "" : "staged"
                section.delegate: Kirigami.ListSectionHeader {
                    id: header

                    required property string section
                    readonly property bool staged: section === "true"

                    width: ListView.view.width
                    text: staged ? i18n("Staged") : i18n("Unstaged")

                    QQC2.ToolButton {
                        objectName: header.staged ? "unstageAll" : "stageAll"
                        text: {
                            if (search.text) {
                                return header.staged ? i18n("Unstage Matching") : i18n("Stage Matching");
                            }
                            return header.staged ? i18n("Unstage All") : i18n("Stage All");
                        }
                        icon.name: header.staged ? "value-decrease" : "value-increase"
                        // Only what is shown, never a file that the filter hides
                        onClicked: repository.changeAll(filter.rows(header.staged), !header.staged)
                    }
                }

                delegate: QQC2.ItemDelegate {
                    id: item

                    required property int row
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
                        repository.currentIndex = row;
                    }
                    onDoubleClicked: {
                        if (!view.stagedOnly) {
                            repository.toggle(row);
                        }
                    }

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: {
                            repository.currentIndex = item.row;
                            menu.index = item.row;
                            menu.staged = item.staged;
                            menu.popup();
                        }
                    }

                    QQC2.ToolTip.text: oldPath ? kind + ": " + oldPath + " → " + (folder ? folder + "/" : "") + name : kind
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.CheckBox {
                            visible: !view.stagedOnly
                            checked: item.staged
                            // The row moves to the other section once git is done.
                            nextCheckState: () => checkState
                            onClicked: repository.toggle(item.row)
                            focusPolicy: Qt.NoFocus
                            Accessible.name: item.staged ? i18n("Unstage") : i18n("Stage")
                        }
                        Kirigami.Icon {
                            source: item.iconName
                            isMask: true
                            color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: Kirigami.Units.iconSizes.small
                        }
                        Kirigami.TitleSubtitle {
                            Layout.fillWidth: true
                            title: item.name
                            subtitle: item.folder
                            selected: item.highlighted
                            elide: Text.ElideMiddle
                        }
                    }
                }

                QQC2.BusyIndicator {
                    anchors.centerIn: parent
                    visible: !repository.isRead && repository.error === ""
                }
                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    objectName: "noFiles"
                    visible: list.count === 0 && repository.isRead
                    icon.name: "vcs-normal"
                    text: {
                        if (search.text) {
                            return i18n("No files found");
                        }
                        return view.stagedOnly ? i18n("No staged files") : i18n("No changes");
                    }
                }
            }
        }
    }
}
