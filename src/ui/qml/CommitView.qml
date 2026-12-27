import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The selected commit: who made it, the message, and the files. All of it scrolls together,
// and the text of the message and the change of each file can be folded.
Rectangle {
    id: view

    signal insertRequested(text: string)

    readonly property var commit: history.commit
    readonly property int fileCount: history.showsTree ? 0 : files.count
    /// The one that was unfolded last with goToFile()
    property int currentFile: -1

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor

    onCommitChanged: {
        currentFile = -1;
        arrival.stop();
        flickable.contentY = 0;
    }

    function goToFile(index: int): void {
        currentFile = index;
        history.setFileExpanded(index, true);
        files.itemAt(index).focusHeader();
        arrival.restart();
        showCurrentFile();
    }

    function showCurrentFile(): void {
        const file = files.itemAt(currentFile);
        if (file) {
            flickable.scrollTo(column.y + list.y + file.y);
        }
    }

    // The change comes a little later, and only then there is room to scroll to it.
    Timer {
        id: arrival

        interval: 500
    }

    component Person: RowLayout {
        id: person

        required property string role
        required property string name
        required property string email
        required property date time

        spacing: Kirigami.Units.smallSpacing

        QQC2.Label {
            text: person.role
            color: Kirigami.Theme.disabledTextColor
        }
        Kirigami.UrlButton {
            text: person.name
            url: "mailto:" + person.email
            externalLink: false

            QQC2.ToolTip.text: person.email
            QQC2.ToolTip.visible: hover.hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

            HoverHandler {
                id: hover
            }
        }
        QQC2.Label {
            Layout.leftMargin: Kirigami.Units.largeSpacing
            text: person.time.toLocaleString(Qt.locale(), Locale.ShortFormat)
            color: Kirigami.Theme.disabledTextColor
        }
    }

    component Fold: QQC2.ToolButton {
        property bool expanded: false

        icon.name: expanded ? "arrow-down" : "arrow-right"
        icon.width: Kirigami.Units.iconSizes.small
        icon.height: Kirigami.Units.iconSizes.small
    }

    component ModeButton: QQC2.Button {
        id: mode

        required property bool tree

        checkable: true
        checked: history.showsTree === tree
        focusPolicy: Qt.TabFocus
        onClicked: {
            history.showsTree = tree;
            checked = Qt.binding(() => history.showsTree === mode.tree); // the click has replaced it
        }
    }

    QQC2.ScrollView {
        anchors.fill: parent
        visible: view.commit.hash !== undefined
        QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

        Flickable {
            id: flickable

            objectName: "commitView"
            contentWidth: width
            contentHeight: column.height + 2 * column.y
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            onContentHeightChanged: {
                if (arrival.running) {
                    arrival.restart(); // More may come.
                    Qt.callLater(view.showCurrentFile);
                }
            }

            function scrollTo(y: real): void {
                contentY = Math.max(0, Math.min(y, contentHeight - height));
            }
            function reveal(item: Item, place: rect): void {
                const y = item.mapToItem(contentItem, 0, place.y).y;
                if (y < contentY) {
                    contentY = y;
                } else if (y + place.height > contentY + height) {
                    contentY = y + place.height - height;
                }
            }

            ColumnLayout {
                id: column

                x: Kirigami.Units.largeSpacing
                y: Kirigami.Units.largeSpacing
                width: flickable.width - 2 * x
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    spacing: Kirigami.Units.largeSpacing

                    Kirigami.Icon {
                        source: "user-symbolic"
                        fallback: "user"
                        implicitWidth: Kirigami.Units.iconSizes.large
                        implicitHeight: Kirigami.Units.iconSizes.large
                    }
                    ColumnLayout {
                        spacing: 0

                        Person {
                            role: i18n("Author")
                            name: view.commit.author ?? ""
                            email: view.commit.email ?? ""
                            time: view.commit.time ?? new Date(0)
                        }
                        Person {
                            objectName: "committer"
                            visible: view.commit.isCommittedLater === true
                            role: i18n("Committer")
                            name: view.commit.committer ?? ""
                            email: view.commit.committerEmail ?? ""
                            time: view.commit.commitTime ?? new Date(0)
                        }
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    QQC2.ToolButton {
                        Layout.alignment: Qt.AlignTop
                        text: (view.commit.hash ?? "").slice(0, 10)
                        icon.name: "edit-copy"
                        onClicked: repository.copyText(view.commit.hash)

                        QQC2.ToolTip.text: i18n("Copy Hash") + "\n" + (view.commit.hash ?? "")
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }

                Kirigami.SelectableLabel {
                    objectName: "commitSubject"
                    Layout.fillWidth: true
                    Layout.topMargin: Kirigami.Units.smallSpacing
                    text: view.commit.subject ?? ""
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    font.bold: true
                }
                Fold {
                    objectName: "foldBody"
                    visible: (view.commit.body ?? "") !== ""
                    text: i18n("Message body")
                    expanded: history.bodyExpanded
                    onClicked: history.bodyExpanded = !history.bodyExpanded
                }
                Kirigami.SelectableLabel {
                    objectName: "commitBody"
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.gridUnit * 1.5
                    Layout.bottomMargin: Kirigami.Units.smallSpacing
                    visible: history.bodyExpanded && text !== ""
                    text: view.commit.body ?? ""
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: view.commit.isMerge === true
                    text: i18n("A merge. The changes are those compared with its first parent.")
                    wrapMode: Text.Wrap
                    color: Kirigami.Theme.disabledTextColor
                }

                RowLayout {
                    spacing: 0

                    Fold {
                        objectName: "expandAll"
                        visible: view.fileCount > 0
                        text: expanded ? i18n("Collapse All") : i18n("Expand All")
                        expanded: history.allExpanded
                        onClicked: history.setAllExpanded(!expanded)
                    }
                    Item {
                        Layout.fillWidth: true
                    }
                    ModeButton {
                        objectName: "showCommitChanges"
                        text: i18n("Changes")
                        tree: false
                    }
                    ModeButton {
                        objectName: "showCommitFiles"
                        text: i18n("Files")
                        tree: true
                    }
                }
                Column {
                    id: list

                    Layout.fillWidth: true
                    visible: !history.showsTree

                    Repeater {
                        id: files

                        model: history.files

                        delegate: CommitFile {
                            id: file

                            width: list.width
                            viewTop: flickable.contentY - column.y - list.y - y
                            viewHeight: flickable.height
                            onInsertRequested: text => view.insertRequested(text)
                            onModeRequested: split => {
                                // All changes get another height, but this one stays where it is.
                                const before = file.mapToItem(flickable, 0, 0).y;
                                splitDiff = split;
                                Qt.callLater(() => flickable.scrollTo(flickable.contentY + file.mapToItem(flickable, 0, 0).y - before));
                            }
                            onRevealRequested: (item, place) => flickable.reveal(item, place)
                        }
                    }
                }
                Column {
                    id: tree

                    Layout.fillWidth: true
                    visible: history.showsTree

                    Repeater {
                        model: history.tree

                        delegate: TreeFile {
                            width: tree.width
                            viewTop: flickable.contentY - column.y - tree.y - y
                            viewHeight: flickable.height
                            onInsertRequested: text => view.insertRequested(text)
                            onRevealRequested: (item, place) => flickable.reveal(item, place)
                        }
                    }
                }
                QQC2.Button {
                    visible: !history.showsTree && history.hiddenFiles > 0
                    text: i18n("Show more files ({count})").replace("{count}", history.hiddenFiles)
                    onClicked: history.showMoreFiles()
                }
                QQC2.Label {
                    visible: !history.showsTree && files.count === 0
                    text: i18n("This commit changes no files")
                    color: Kirigami.Theme.disabledTextColor
                }
            }
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: view.commit.hash === undefined && !history.loading
        text: i18n("No commit is selected")
    }
}
