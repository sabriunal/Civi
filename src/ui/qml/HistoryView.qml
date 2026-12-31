import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import io.github.sabriunal.Civi
import org.kde.kirigami as Kirigami

// The commits, and what each of them changed. The branches are beside it, in RefList.
QQC2.SplitView {
    id: view

    // Not the property of the context, because a submodule has another history
    required property var history
    /// Where the submodule is, with a slash at the end; empty for the open repository, for which there is more to do
    property string folder: ""
    readonly property bool isSubmodule: folder !== ""

    // The same width in each line, with room for a long day and month
    TextMetrics {
        id: timeSize

        font: Kirigami.Theme.defaultFont
        text: formatTime(new Date(2022, 8, 28, 20, 58), dateFormat)
    }

    FontMetrics {
        id: subjectSize

        font: Kirigami.Theme.defaultFont
    }

    /// For a submodule: whether its commits can be staged, or unstaged if they are
    property bool canStage: false
    property bool staged: false

    signal stageRequested(index: int)
    signal insertRequested(text: string)
    /// All files as they were after a commit
    signal filesRequested(hash: string)

    readonly property alias search: search

    Shortcut {
        sequence: "Ctrl+PgUp"
        enabled: view.visible && !view.isSubmodule && commitView.currentFile > 0
        onActivated: commitView.goToFile(commitView.currentFile - 1)
    }
    Shortcut {
        sequence: "Ctrl+PgDown"
        enabled: view.visible && !view.isSubmodule && commitView.currentFile + 1 < commitView.fileCount
        onActivated: commitView.goToFile(commitView.currentFile + 1)
    }

    orientation: historySideBySide && width > Kirigami.Units.gridUnit * 48 ? Qt.Horizontal : Qt.Vertical

    Binding {
        target: history
        property: "active"
        value: view.visible
        // That of a submodule is shown in two windows.
        when: !view.isSubmodule
    }

    // The name of a branch or tag
    component Badge: Rectangle {
        property alias text: name.text
        /// Whether it is the current branch
        property bool isHead: false
        property string kind
        /// The name is shortened to stay within this width.
        property real limit: Infinity

        // Always the same, because the pale backgrounds of a color theme can hardly be told apart
        color: ({
                branch: "#1f5c99",
                remote: "#2f7a33",
                tag: "#a34a00"
            })[kind] ?? "#5a646e"
        border.color: Qt.lighter(color, 1.5) // for a row that is selected
        width: content.width + Kirigami.Units.largeSpacing
        height: name.implicitHeight + 2
        radius: Kirigami.Units.cornerRadius

        Row {
            id: content

            anchors.centerIn: parent

            QQC2.Label {
                objectName: "headMark"
                visible: isHead
                text: "HEAD"
                font: Kirigami.Theme.smallFont
                color: "#7ff0ff"
            }
            QQC2.Label {
                visible: isHead
                text: " -> "
                textFormat: Text.PlainText
                font: Kirigami.Theme.smallFont
                color: "white"
            }
            QQC2.Label {
                id: name

                width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 10, Math.max(Kirigami.Units.gridUnit, limit - x - Kirigami.Units.largeSpacing))
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font: Kirigami.Theme.smallFont
                color: "white"
            }
        }
    }

    component Pane: Rectangle {
        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false
        color: Kirigami.Theme.backgroundColor
    }

    /// Hidden by moving the line above it to the edge, as in gitg. In a submodule, this is not remembered.
    property bool commitHidden: !isSubmodule && !history.showsCommit
    /// The part of the list, below and beside the commit
    property real listShare: 0.42
    property real listShareBeside: 0.5
    readonly property bool isBeside: orientation === Qt.Horizontal

    function hideCommit(hide: bool): void {
        commitHidden = hide;
        if (!isSubmodule) {
            history.showsCommit = !hide;
        }
        // The line may have been moved, which sets these.
        list.QQC2.SplitView.preferredHeight = Qt.binding(() => view.height * view.listShare);
        list.QQC2.SplitView.preferredWidth = Qt.binding(() => view.width * view.listShareBeside);
        commitView.QQC2.SplitView.preferredHeight = 0;
        commitView.QQC2.SplitView.preferredWidth = 0;
    }
    onResizingChanged: {
        if (resizing) {
            return;
        }
        const size = isBeside ? commitView.width : commitView.height;
        const least = isBeside ? commitView.leastWidth : commitView.leastHeight;
        // A small movement is enough to bring it back.
        const hide = size < (commitHidden ? Kirigami.Units.gridUnit : least / 2);
        if (!hide) {
            const all = isBeside ? width : height;
            const share = Math.min(isBeside ? list.width : list.height, all - least) / all;
            if (isBeside) {
                listShareBeside = share;
            } else {
                listShare = share;
            }
        }
        hideCommit(hide);
    }

    Pane {
        id: list

        // The first one that fills the view does.
        QQC2.SplitView.fillHeight: view.commitHidden
        QQC2.SplitView.fillWidth: view.commitHidden
        QQC2.SplitView.preferredHeight: view.height * view.listShare
        QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 7
        QQC2.SplitView.preferredWidth: view.width * view.listShareBeside
        QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 24

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            SearchBar {
                id: search

                fieldName: "historySearch"
                list: commits
                placeholderText: i18n("Search commits…")
                onTextChanged: history.searchText = text
                onClosed: history.period = 0

                // Such as from the menu of a file. What is searched for must be seen.
                Connections {
                    target: history
                    function onSearchChanged(): void {
                        if (history.searchText !== search.text) {
                            search.open = history.searchText !== "";
                            search.text = history.searchText;
                        }
                    }
                }

                Connections {
                    target: repository
                    function onRepositoryChanged(): void {
                        search.close();
                    }
                }

                QQC2.ComboBox {
                    objectName: "historySearchField"
                    // In the order of HistoryQuery::Field
                    model: [i18n("Message or hash"), i18n("Author"), i18n("File or folder")]
                    currentIndex: history.searchField
                    onActivated: index => history.searchField = index
                    Accessible.name: i18n("Search in")
                }
                PeriodFilter {
                    history: view.history
                }
            }

            RowLayout {
                id: header

                objectName: "historyHeader"
                visible: history.showsHeader && commits.count > 0
                spacing: Kirigami.Units.smallSpacing
                // As in the rows, which may leave room for the scroll bar
                Layout.leftMargin: commits.rowPadding
                Layout.preferredWidth: commits.width - 2 * Layout.leftMargin
                Layout.preferredHeight: Kirigami.Units.gridUnit * 1.6

                Repeater {
                    model: history.shownColumns

                    delegate: QQC2.Label {
                        required property string modelData

                        objectName: "header-" + modelData
                        readonly property real space: commits.columnWidths[modelData] ?? 0
                        Layout.minimumWidth: space
                        Layout.preferredWidth: space
                        Layout.maximumWidth: space
                        text: columnNames.of(modelData)
                        elide: Text.ElideRight
                        font.bold: true
                    }
                }
            }
            ColumnNames {
                id: columnNames
            }
            Kirigami.Separator {
                Layout.fillWidth: true
                visible: header.visible
            }
            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    id: commits

                    objectName: "commits"
                    model: history.commits
                    clip: true
                    activeFocusOnTab: true
                    reuseItems: true
                    Accessible.name: i18n("Commits")

                    // How wide each column is. The subject takes what is left; with too little room, the
                    // others get narrower.
                    readonly property real rowPadding: currentItem?.leftPadding ?? 0
                    readonly property var columnWidths: {
                        const unit = Kirigami.Units.gridUnit;
                        const time = Math.max(unit * 7, timeSize.advanceWidth + unit);
                        const wanted = {
                            author: unit * 8,
                            time: time,
                            committer: unit * 8,
                            commitTime: time,
                            hash: unit * 5
                        };
                        const others = history.shownColumns.filter(name => name !== "subject");
                        const room = width - 2 * rowPadding - others.length * Kirigami.Units.smallSpacing;
                        const sum = others.reduce((sum, name) => sum + wanted[name], 0);
                        const scale = sum > 0 ? Math.max(0, Math.min(1, (room - unit * 6) / sum)) : 1;
                        const widths = {};
                        let left = room;
                        for (const name of others) {
                            widths[name] = Math.floor(wanted[name] * scale);
                            left -= widths[name];
                        }
                        widths.subject = Math.max(0, left);
                        return widths;
                    }

                    currentIndex: -1
                    function follow(): void {
                        currentIndex = history.currentIndex;
                        positionViewAtIndex(currentIndex, ListView.Contain);
                    }
                    Component.onCompleted: follow()
                    Connections {
                        target: history
                        function onCurrentIndexChanged(): void {
                            commits.follow();
                        }
                    }
                    function select(place: int): void {
                        if (count > 0) {
                            history.currentIndex = Math.max(0, Math.min(count - 1, place));
                        }
                    }
                    readonly property int page: Math.max(1, Math.floor(height / (currentItem?.height ?? height)) - 1)
                    Keys.onPressed: event => {
                        const step = ({
                                [Qt.Key_Up]: -1,
                                [Qt.Key_Down]: 1,
                                [Qt.Key_PageUp]: -page,
                                [Qt.Key_PageDown]: page,
                                [Qt.Key_Home]: -count,
                                [Qt.Key_End]: count
                            })[event.key];
                        if (step && !(event.modifiers & Qt.ControlModifier)) {
                            select(currentIndex + step);
                            event.accepted = true;
                        }
                    }

                    RefDialog {
                        id: refDialog
                    }
                    FileDialog {
                        id: patchDialog

                        property string hash

                        title: i18n("Save Patch File")
                        fileMode: FileDialog.SaveFile
                        defaultSuffix: "patch"
                        nameFilters: [i18n("Patches") + " (*.patch)"]
                        currentFolder: StandardPaths.writableLocation(StandardPaths.HomeLocation)
                        onAccepted: repository.savePatch(hash, selectedFile)
                    }
                    QQC2.Menu {
                        id: commitMenu

                        objectName: "commitMenu"
                        property int index: -1
                        // The message is only known of the commit that is shown.
                        readonly property bool isShown: history.commit.hash === history.hash(index)

                        QQC2.MenuItem {
                            objectName: "stageCommit"
                            text: view.staged ? i18n("Unstage from This Commit On") : i18n("Stage up to This Commit")
                            icon.name: view.staged ? "value-decrease" : "value-increase"
                            visible: view.canStage
                            height: visible ? implicitHeight : 0
                            onTriggered: view.stageRequested(commitMenu.index)
                        }
                        QQC2.MenuSeparator {
                            visible: view.canStage
                            height: visible ? implicitHeight : 0
                        }
                        QQC2.MenuItem {
                            text: i18n("Copy Hash")
                            icon.name: "edit-copy"
                            onTriggered: repository.copyText(history.hash(commitMenu.index))
                        }
                        QQC2.MenuItem {
                            text: i18n("Copy Message")
                            icon.name: "edit-copy"
                            enabled: commitMenu.isShown
                            onTriggered: repository.copyText(history.commit.message)
                        }
                        QQC2.MenuItem {
                            text: i18n("Add to Message")
                            icon.name: "insert-text"
                            enabled: commitMenu.isShown
                            onTriggered: view.insertRequested(history.commit.message)
                        }
                        QQC2.MenuItem {
                            objectName: "browseFiles"
                            text: i18n("Browse Files")
                            icon.name: "folder-symbolic"
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                            onTriggered: view.filesRequested(history.hash(commitMenu.index))
                        }
                        QQC2.MenuSeparator {
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                        }
                        QQC2.MenuItem {
                            objectName: "pickCommit"
                            text: i18n("Cherry-Pick onto “{branch}”…").replace("{branch}", () => repository.branch)
                            icon.name: "vcs-commit"
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                            enabled: commitMenu.isShown && !history.commit.isMerge && repository.branch !== "" && !repository.isMerging && repository.conflictCount === 0
                            onTriggered: repository.pick(history.commit.hash, history.commit.subject)
                        }
                        QQC2.MenuItem {
                            text: i18n("Create Patch…")
                            icon.name: "document-save"
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                            enabled: commitMenu.isShown && !history.commit.isMerge
                            onTriggered: {
                                patchDialog.hash = history.commit.hash;
                                patchDialog.selectedFile = patchDialog.currentFolder + "/" + encodeURIComponent(history.patchName(commitMenu.index));
                                patchDialog.open();
                            }
                        }
                        QQC2.MenuSeparator {
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                        }
                        QQC2.MenuItem {
                            text: i18n("Create Branch…")
                            icon.name: "vcs-branch"
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                            onTriggered: refDialog.ask("branch", history.hash(commitMenu.index))
                        }
                        QQC2.MenuItem {
                            text: i18n("Create Tag…")
                            icon.name: "tag-symbolic"
                            visible: !view.isSubmodule
                            height: visible ? implicitHeight : 0
                            onTriggered: refDialog.ask("tag", history.hash(commitMenu.index))
                        }
                    }

                    delegate: QQC2.ItemDelegate {
                        id: row

                        required property int index
                        required property string subject
                        required property string author
                        required property date time
                        required property string committer
                        required property date commitTime
                        required property string hash
                        required property var refs
                        required property int lane
                        required property int laneColor
                        required property int lanes
                        required property var lines

                        width: ListView.view.width
                        height: Math.round(Kirigami.Units.gridUnit * 1.6)
                        topPadding: 0
                        bottomPadding: 0
                        text: subject
                        highlighted: ListView.isCurrentItem
                        Accessible.description: author
                        onClicked: {
                            commits.forceActiveFocus();
                            history.currentIndex = index;
                        }
                        onDoubleClicked: {
                            if (view.commitHidden) {
                                view.hideCommit(false);
                            }
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: {
                                history.currentIndex = row.index;
                                commitMenu.index = row.index;
                                commitMenu.popup();
                            }
                        }

                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing

                            Repeater {
                                model: history.shownColumns

                                delegate: RowLayout {
                                    id: cell

                                    required property string modelData
                                    readonly property bool isSubject: modelData === "subject"

                                    spacing: Kirigami.Units.smallSpacing
                                    clip: true // Nothing may lie over the next column.
                                    readonly property real space: commits.columnWidths[modelData] ?? 0
                                    Layout.fillHeight: true
                                    Layout.minimumWidth: space
                                    Layout.preferredWidth: space
                                    Layout.maximumWidth: space

                                    Loader {
                                        Layout.fillHeight: true
                                        active: cell.isSubject
                                        visible: active
                                        sourceComponent: marks
                                    }
                                    QQC2.Label {
                                        objectName: "cell-" + cell.modelData
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0 // The names of branches leave room for it.
                                        text: ({
                                                subject: () => row.subject,
                                                author: () => row.author,
                                                time: () => formatTime(row.time, dateFormat),
                                                committer: () => row.committer,
                                                commitTime: () => formatTime(row.commitTime, dateFormat),
                                                hash: () => row.hash.slice(0, 10)
                                            })[cell.modelData]()
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: row.highlighted ? Kirigami.Theme.highlightedTextColor : cell.isSubject ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                                    }
                                }
                            }
                        }
                        Component {
                            id: marks

                            RowLayout {
                                spacing: Kirigami.Units.smallSpacing

                                CommitGraph {
                                    id: graph

                                    // Very many lines must not push the text away.
                                    Layout.preferredWidth: Math.min(row.lanes, 16) * laneWidth
                                    Layout.fillHeight: true
                                    clip: true
                                    lane: row.lane
                                    laneColor: row.laneColor
                                    lines: row.lines
                                }
                                Item {
                                    id: badges

                                    objectName: "badges"
                                    // What the lines leave, and what the start of the subject leaves of it
                                    readonly property real allRoom: Math.max(0, (commits.columnWidths.subject ?? 0) - graph.Layout.preferredWidth - 3 * Kirigami.Units.smallSpacing)
                                    readonly property real room: allRoom - Math.min(Kirigami.Units.gridUnit * 6, subjectSize.advanceWidth(row.subject))
                                    // The items are not known to the binding below.
                                    property int changes: 0
                                    /// How many names fit, together with the number of the others if there are any
                                    readonly property int fitting: {
                                        changes;
                                        let used = 0;
                                        for (let i = 0; i < names.count; ++i) {
                                            used += (names.itemAt(i)?.width ?? 0) + (i > 0 ? line.spacing : 0);
                                            const others = i + 1 < names.count ? line.spacing + more.width : 0;
                                            // The first one is always shown, because it may be HEAD.
                                            if (used + others > room) {
                                                return Math.max(i, 1);
                                            }
                                        }
                                        return names.count;
                                    }

                                    visible: names.count > 0
                                    implicitWidth: line.width
                                    implicitHeight: line.height

                                    Row {
                                        id: line

                                        spacing: Kirigami.Units.smallSpacing

                                        Repeater {
                                            id: names

                                            model: row.refs
                                            onItemAdded: ++badges.changes
                                            onItemRemoved: ++badges.changes

                                            delegate: Badge {
                                                required property var modelData
                                                required property int index

                                                visible: index < badges.fitting
                                                text: modelData.name
                                                isHead: modelData.isCurrent && !modelData.isDetached
                                                kind: modelData.kind
                                                // With room for the number of the others
                                                limit: index > 0 ? Infinity : badges.allRoom - (names.count > 1 ? Kirigami.Units.gridUnit * 2 : 0)
                                            }
                                        }
                                        Badge {
                                            id: more

                                            objectName: "moreRefs"
                                            visible: badges.fitting < names.count
                                            text: "+" + (names.count - badges.fitting)

                                            HoverHandler {
                                                id: hover
                                            }
                                            QQC2.ToolTip.text: row.refs.slice(badges.fitting).map(ref => ref.name).join("\n")
                                            QQC2.ToolTip.visible: hover.hovered
                                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                        }
                                    }
                                }
                            }
                        }
                    }

                    QQC2.BusyIndicator {
                        anchors.centerIn: parent
                        visible: history.loading && commits.count === 0
                    }
                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.gridUnit * 4
                        visible: !history.loading && commits.count === 0
                        text: history.error || (history.searchText || history.period > 0 ? i18n("No commits found") : i18n("There are no commits yet"))
                    }
                }
            }
        }
    }

    CommitView {
        id: commitView

        readonly property real leastHeight: Kirigami.Units.gridUnit * 8
        readonly property real leastWidth: Kirigami.Units.gridUnit * 20

        history: view.history
        folder: view.folder
        clip: true
        enabled: !view.commitHidden

        QQC2.SplitView.fillHeight: true
        QQC2.SplitView.minimumHeight: view.resizing || view.commitHidden ? 0 : leastHeight
        QQC2.SplitView.preferredHeight: 0
        QQC2.SplitView.fillWidth: true
        QQC2.SplitView.minimumWidth: view.resizing || view.commitHidden ? 0 : leastWidth
        QQC2.SplitView.preferredWidth: 0
    }
}
