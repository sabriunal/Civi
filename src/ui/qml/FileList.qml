import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.Civi
import org.kde.kirigami as Kirigami

Rectangle {
    id: view

    /// Shows only the staged files, and does not change them
    property bool stagedOnly: false

    readonly property alias search: search

    /// Whether the changes of all files of a group are shown
    readonly property bool showsAll: !stagedOnly && repository.overview >= 0

    /// The rows of the selected files, but only those that are shown, never one that the filter hides
    property list<int> chosen: []
    readonly property bool several: !stagedOnly && chosen.length > 1

    function updateChosen(): void {
        chosen = Array.from(repository.chosen).filter(row => filter.placeOf(row) >= 0);
    }

    /// Stages or unstages the selected files
    function changeChosen(): void {
        if (chosen.length > 1 || (showsAll && chosen.length > 0)) {
            repository.changeAll(chosen, !repository.isStaged(chosen[0]));
        } else if (chosen.length > 0) {
            repository.toggle(chosen[0]);
        }
    }

    function changeAll(group: int): void {
        // Only what is shown, never a file that the filter hides
        repository.changeAll(filter.rows(group), group !== 0);
    }

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor

    Connections {
        target: repository
        function onRepositoryChanged(): void {
            search.close();
        }
        function onChosenChanged(): void {
            view.updateChosen();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        SearchBar {
            id: search

            fieldName: "fileSearch"
            pinned: !view.stagedOnly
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
                    hasSubmodules: repository.hasSubmodules
                    text: search.text
                    onChanged: {
                        list.anchor = -1;
                        list.follow();
                        view.updateChosen();
                    }
                }
                clip: true
                activeFocusOnTab: true
                Accessible.name: i18n("Changed files")

                // The list sets its own index when the model changes, so it is only told ours.
                currentIndex: -1
                function follow(): void {
                    currentIndex = filter.placeOf(repository.currentIndex);
                }
                Component.onCompleted: {
                    follow();
                    view.updateChosen();
                }
                Connections {
                    target: repository
                    function onCurrentIndexChanged(): void {
                        list.follow();
                    }
                }

                /// Where a selection of several files began; -1 if it is the current one
                property int anchor: -1

                /// Selects all files from the first one to this place, as far as they are all staged, or none is
                function extend(place: int): void {
                    if (count === 0) {
                        return;
                    }
                    if (view.stagedOnly || currentIndex < 0) {
                        select(place);
                        return;
                    }
                    const from = anchor < 0 ? currentIndex : anchor;
                    const to = Math.max(0, Math.min(count - 1, place));
                    const step = to < from ? -1 : 1;
                    const staged = filter.groupAt(from) === 0;
                    const rows = [];
                    let last = from;
                    for (let i = from; i !== to + step && (filter.groupAt(i) === 0) === staged; i += step) {
                        rows.push(filter.rowAt(i));
                        last = i;
                    }
                    repository.choose(rows, filter.rowAt(last));
                    anchor = from;
                }
                /// Adds a file to those selected, or takes it out
                function toggleChosen(row: int): void {
                    if (view.stagedOnly) {
                        repository.currentIndex = row;
                        return;
                    }
                    const rows = view.chosen.filter(other => other !== row);
                    if (rows.length === view.chosen.length) {
                        const fits = rows.length > 0 && repository.isStaged(rows[0]) === repository.isStaged(row);
                        repository.choose(fits ? rows.concat(row) : [row], row);
                    } else if (rows.length > 0) {
                        repository.choose(rows, rows[rows.length - 1]);
                    }
                    anchor = filter.placeOf(row);
                }

                function select(place: int): void {
                    anchor = -1;
                    if (count > 0) {
                        repository.currentIndex = filter.rowAt(Math.max(0, Math.min(count - 1, place)));
                    }
                }
                Keys.onUpPressed: event => event.modifiers & Qt.ShiftModifier ? extend(currentIndex - 1) : select(currentIndex - 1)
                Keys.onDownPressed: event => event.modifiers & Qt.ShiftModifier ? extend(currentIndex + 1) : select(currentIndex + 1)
                Keys.onSpacePressed: {
                    if (!view.stagedOnly) {
                        view.changeChosen();
                    }
                }

                Keys.onPressed: event => {
                    if (event.matches(StandardKey.SelectAll) && !view.stagedOnly && currentIndex >= 0) {
                        repository.showOverview(filter.groupAt(currentIndex));
                        event.accepted = true;
                    }
                }

                // Not beside the list: a ScrollView only shows a list that is its only content.
                QQC2.Menu {
                    id: menu

                    property int index: -1
                    property bool staged
                    property bool conflicted: false
                    property bool isSubmodule: false
                    // It is about all selected files then.
                    readonly property bool several: view.several

                    objectName: view.stagedOnly ? "stagedFileMenu" : "changedFileMenu"
                    onAboutToShow: {
                        conflicted = repository.isConflicted(index);
                        isSubmodule = repository.isSubmodule(index);
                    }

                    QQC2.MenuItem {
                        readonly property bool resolves: menu.conflicted && !menu.several

                        text: menu.staged ? i18n("Unstage") : resolves ? i18n("Mark as Resolved") : i18n("Stage")
                        icon.name: menu.staged ? "value-decrease" : resolves ? "checkmark" : "value-increase"
                        visible: !view.stagedOnly
                        enabled: !menu.several || repository.canChangeAny(view.chosen)
                        onTriggered: menu.several ? view.changeChosen() : repository.toggle(menu.index)
                    }
                    QQC2.MenuItem {
                        text: i18n("Discard Changes…")
                        icon.name: "edit-undo"
                        visible: !view.stagedOnly
                        enabled: !menu.staged && (menu.several ? repository.canDiscardAny(view.chosen) : repository.canDiscard(menu.index))
                        onTriggered: menu.several ? repository.discardFiles(view.chosen) : repository.discardFile(menu.index)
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
                        text: menu.several ? i18n("Copy Names") : i18n("Copy Name")
                        icon.name: "edit-copy"
                        onTriggered: repository.copyText(menu.several ? view.chosen.map(row => repository.path(row)).join("\n") : repository.path(menu.index))
                    }
                    QQC2.MenuItem {
                        text: menu.isSubmodule ? i18n("Open Submodule") : i18n("Open File")
                        icon.name: menu.isSubmodule ? "folder-git" : "document-open"
                        visible: !menu.several
                        height: visible ? implicitHeight : 0
                        onTriggered: repository.openFile(menu.index)
                    }
                }

                // The headings belong to the file below them and not to sections of the list, which would
                // leave out those without files.
                delegate: Column {
                    id: entry

                    required property int row
                    required property int group
                    required property var headings
                    required property string name
                    required property string folder
                    required property string oldPath
                    required property string kind
                    required property string iconName
                    required property bool staged

                    readonly property string path: folder ? folder + "/" + name : name

                    width: ListView.view.width

                    Repeater {
                        model: entry.headings

                        FileGroup {
                            required property int modelData

                            width: entry.width
                            group: modelData
                            isEmpty: group !== entry.group
                            filtered: search.text !== ""
                            hasFiles: filter.hasFiles(group)
                            onChangeRequested: view.changeAll(group)
                        }
                    }
                    QQC2.ItemDelegate {
                        id: item

                        width: parent.width
                        text: entry.path
                        highlighted: view.stagedOnly ? entry.ListView.isCurrentItem : view.chosen.includes(entry.row)
                        Accessible.name: entry.kind + " " + entry.path
                        onClicked: {
                            list.forceActiveFocus();
                            const modifiers = keyboardModifiers();
                            if (modifiers & Qt.ControlModifier) {
                                list.toggleChosen(entry.row);
                            } else if (modifiers & Qt.ShiftModifier) {
                                list.extend(filter.placeOf(entry.row));
                            } else {
                                list.anchor = -1;
                                repository.currentIndex = entry.row;
                            }
                        }
                        onDoubleClicked: {
                            if (!view.stagedOnly && !(keyboardModifiers() & (Qt.ControlModifier | Qt.ShiftModifier))) {
                                repository.toggle(entry.row);
                            }
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: {
                                if (!view.several || !view.chosen.includes(entry.row)) {
                                    list.anchor = -1;
                                    repository.currentIndex = entry.row;
                                }
                                menu.index = entry.row;
                                menu.staged = entry.staged;
                                menu.popup();
                            }
                        }

                        QQC2.ToolTip.text: entry.kind + ": " + (entry.oldPath ? entry.oldPath + " → " : "") + entry.path
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing

                            Kirigami.Icon {
                                source: entry.iconName
                                isMask: true
                                color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                implicitWidth: Kirigami.Units.iconSizes.small
                                implicitHeight: Kirigami.Units.iconSizes.small
                            }
                            QQC2.Label {
                                objectName: "filePath"
                                Layout.fillWidth: true
                                text: entry.path
                                textFormat: Text.PlainText
                                // The end is the name, and the tooltip has all of it.
                                elide: Text.ElideMiddle
                                color: item.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                            }
                        }
                    }
                }
                footer: Column {
                    width: ListView.view.width
                    visible: repository.isRead

                    Repeater {
                        model: filter.emptyGroups

                        FileGroup {
                            required property int modelData

                            width: parent.width
                            group: modelData
                            isEmpty: true
                            filtered: search.text !== ""
                            hasFiles: filter.hasFiles(group)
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
                    visible: view.stagedOnly && list.count === 0 && repository.isRead
                    icon.name: "vcs-normal"
                    text: i18n("No staged files")
                }
            }
        }
    }
}
