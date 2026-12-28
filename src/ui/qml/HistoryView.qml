import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The commits, and what each of them changed. The branches are beside it, in RefList.
QQC2.SplitView {
    id: view

    // The same width in each line, with room for a long day and month
    TextMetrics {
        id: timeSize

        font: Kirigami.Theme.defaultFont
        text: formatTime(new Date(2022, 8, 28, 20, 58), dateFormat)
    }

    signal insertRequested(text: string)
    /// All files as they were after a commit
    signal filesRequested(hash: string)

    readonly property alias search: search

    Shortcut {
        sequence: "Ctrl+PgUp"
        enabled: view.visible && commitView.currentFile > 0
        onActivated: commitView.goToFile(commitView.currentFile - 1)
    }
    Shortcut {
        sequence: "Ctrl+PgDown"
        enabled: view.visible && commitView.currentFile + 1 < commitView.fileCount
        onActivated: commitView.goToFile(commitView.currentFile + 1)
    }

    orientation: Qt.Vertical

    Binding {
        target: history
        property: "active"
        value: view.visible
    }

    component Pane: Rectangle {
        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false
        color: Kirigami.Theme.backgroundColor
    }

    Pane {
        QQC2.SplitView.preferredHeight: view.height * 0.42
        QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 7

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
                PeriodFilter {}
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

                        title: i18n("Save Patch")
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
                            onTriggered: view.filesRequested(history.hash(commitMenu.index))
                        }
                        QQC2.MenuSeparator {}
                        QQC2.MenuItem {
                            objectName: "pickCommit"
                            text: i18n("Cherry-Pick onto “{branch}”…").replace("{branch}", () => repository.branch)
                            icon.name: "vcs-commit"
                            enabled: commitMenu.isShown && !history.commit.isMerge && repository.branch !== "" && !repository.isMerging && repository.conflictCount === 0
                            onTriggered: repository.pick(history.commit.hash, history.commit.subject)
                        }
                        QQC2.MenuItem {
                            text: i18n("Create Patch…")
                            icon.name: "document-save"
                            enabled: commitMenu.isShown && !history.commit.isMerge
                            onTriggered: {
                                patchDialog.hash = history.commit.hash;
                                patchDialog.selectedFile = patchDialog.currentFolder + "/" + encodeURIComponent(history.patchName(commitMenu.index));
                                patchDialog.open();
                            }
                        }
                        QQC2.MenuSeparator {}
                        QQC2.MenuItem {
                            text: i18n("New Branch Here…")
                            icon.name: "vcs-branch"
                            onTriggered: refDialog.ask("branch", history.hash(commitMenu.index))
                        }
                        QQC2.MenuItem {
                            text: i18n("New Tag Here…")
                            icon.name: "tag-symbolic"
                            onTriggered: refDialog.ask("tag", history.hash(commitMenu.index))
                        }
                    }

                    delegate: QQC2.ItemDelegate {
                        id: row

                        required property int index
                        required property string subject
                        required property string author
                        required property date time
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

                            CommitGraph {
                                // Very many lines must not push the text away.
                                Layout.preferredWidth: Math.min(row.lanes, 16) * laneWidth
                                Layout.fillHeight: true
                                clip: true
                                lane: row.lane
                                laneColor: row.laneColor
                                lines: row.lines
                            }
                            Repeater {
                                model: row.refs

                                delegate: Rectangle {
                                    id: badge

                                    required property var modelData

                                    implicitWidth: Math.min(name.implicitWidth, Kirigami.Units.gridUnit * 10) + Kirigami.Units.largeSpacing
                                    implicitHeight: name.implicitHeight + 2
                                    radius: Kirigami.Units.cornerRadius
                                    color: ({
                                            branch: Kirigami.Theme.positiveBackgroundColor,
                                            tag: Kirigami.Theme.neutralBackgroundColor
                                        })[modelData.kind] ?? Kirigami.Theme.activeBackgroundColor

                                    QQC2.Label {
                                        id: name

                                        anchors.centerIn: parent
                                        width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 10)
                                        text: badge.modelData.name
                                        textFormat: Text.PlainText
                                        elide: Text.ElideMiddle
                                        font.bold: badge.modelData.isCurrent
                                    }
                                }
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: Kirigami.Units.gridUnit * 6
                                text: row.subject
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                            }
                            QQC2.Label {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                                text: row.author
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                            }
                            QQC2.Label {
                                Layout.preferredWidth: Math.max(Kirigami.Units.gridUnit * 7, timeSize.advanceWidth + Kirigami.Units.gridUnit)
                                horizontalAlignment: Text.AlignRight
                                elide: Text.ElideRight
                                text: formatTime(row.time, dateFormat)
                                color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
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

        QQC2.SplitView.fillHeight: true
        QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 8
        onInsertRequested: text => view.insertRequested(text)
    }
}
