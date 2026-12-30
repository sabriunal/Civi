import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// All files of a branch, or of the commit that is selected in the history: the tree, and beside it the
// file that was chosen, with the commit that changed it last.
QQC2.SplitView {
    id: view

    /// The FileBrowser to show
    required property var browser
    /// Whether they are those of a commit that is chosen elsewhere
    property bool ofCommit: false

    signal insertRequested(text: string)
    signal historyRequested(path: string)
    signal commitRequested(hash: string)
    signal fileRequested(hash: string, path: string)

    readonly property alias search: search

    orientation: Qt.Horizontal

    Binding {
        target: view.browser
        property: "active"
        value: view.visible
    }
    Connections {
        target: repository
        function onRepositoryChanged(): void {
            search.close();
        }
    }

    component Entry: QQC2.ItemDelegate {
        id: entry

        property string path
        property int depth: 0
        property string iconName
        property string arrow

        width: ListView.view.width
        highlighted: ListView.isCurrentItem

        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing

            // Not as padding, because the highlight would start there, too
            Item {
                visible: entry.depth > 0
                implicitWidth: entry.depth * Kirigami.Units.gridUnit - parent.spacing
            }
            Kirigami.Icon {
                source: entry.arrow
                visible: entry.arrow !== ""
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
            }
            Kirigami.Icon {
                source: entry.iconName
                visible: entry.iconName !== ""
                // Files stand below the names of folders.
                Layout.leftMargin: entry.arrow === "" ? Kirigami.Units.iconSizes.small + Kirigami.Units.smallSpacing : 0
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: entry.text
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                color: entry.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            }
        }
    }

    Rectangle {
        QQC2.SplitView.preferredWidth: Kirigami.Units.gridUnit * 17
        QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 10

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false
        color: Kirigami.Theme.backgroundColor

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            QQC2.ComboBox {
                id: places

                visible: !view.ofCommit
                objectName: "filesRef"
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                enabled: view.browser.hasFiles
                model: view.browser.refs
                textRole: "name"
                valueRole: "id"
                displayText: view.browser.placeName
                currentIndex: view.browser.refs.findIndex(ref => ref.id === view.browser.ref)
                onActivated: index => {
                    view.browser.chooseRef(view.browser.refs[index].id);
                    currentIndex = Qt.binding(() => view.browser.refs.findIndex(ref => ref.id === view.browser.ref));
                }
                Accessible.name: i18n("Branch or tag")

                delegate: QQC2.ItemDelegate {
                    required property int index
                    required property var modelData

                    width: ListView.view.width
                    text: modelData.name
                    icon.name: modelData.kind === "tag" ? "tag-symbolic" : modelData.kind === "remote" ? "network-connect" : "vcs-branch"
                    highlighted: places.highlightedIndex === index
                }

                QQC2.ToolTip.text: i18n("Branch or tag whose files are shown")
                QQC2.ToolTip.visible: hovered && !popup.visible
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            QQC2.CheckBox {
                objectName: "onlyChanged"
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                visible: view.ofCommit
                text: i18n("Only Changed")
                checked: view.browser.onlyChanged
                onClicked: {
                    view.browser.onlyChanged = checked;
                    checked = Qt.binding(() => view.browser.onlyChanged);
                }

                QQC2.ToolTip.text: i18n("Show only the files that were added or changed in the selected commit")
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            SearchBar {
                id: search

                fieldName: view.ofCommit ? "commitFileSearch" : "browserSearch"
                list: view.browser.searchText.trim() === "" ? tree : found
                placeholderText: i18n("Find a file…")
                onTextChanged: view.browser.searchText = text
            }
            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: view.browser.searchText.trim() === ""
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    id: tree

                    /// The folder or file that is highlighted. The list forgets it when it changes.
                    property string wanted

                    objectName: "fileTree"
                    model: view.browser.tree
                    clip: true
                    reuseItems: true
                    activeFocusOnTab: true
                    currentIndex: -1
                    Accessible.name: i18n("Files")

                    function follow(): void {
                        currentIndex = view.browser.rowOf(wanted);
                    }
                    function choose(row: int): void {
                        const item = itemAtIndex(Math.max(0, Math.min(count - 1, row)));
                        if (item) {
                            item.choose();
                        }
                    }
                    onCountChanged: Qt.callLater(follow)
                    Connections {
                        target: view.browser
                        function onPathChanged(): void {
                            tree.wanted = view.browser.path;
                            tree.follow();
                            tree.positionViewAtIndex(tree.currentIndex, ListView.Contain);
                        }
                    }
                    Component.onCompleted: {
                        wanted = view.browser.path;
                        follow();
                    }

                    Keys.onUpPressed: choose(currentIndex - 1)
                    Keys.onDownPressed: choose(currentIndex + 1)
                    Keys.onRightPressed: {
                        if (currentItem?.kind === "folder" && !currentItem.expanded) {
                            view.browser.toggle(currentIndex);
                        }
                    }
                    Keys.onLeftPressed: {
                        if (currentItem?.kind === "folder" && currentItem.expanded) {
                            view.browser.toggle(currentIndex);
                        } else if (wanted.includes("/")) {
                            choose(view.browser.rowOf(wanted.slice(0, wanted.lastIndexOf("/"))));
                        }
                    }
                    Keys.onReturnPressed: currentItem?.clicked()
                    Keys.onEnterPressed: currentItem?.clicked()

                    delegate: Entry {
                        id: row

                        required property int index
                        required property string name
                        required path
                        required depth
                        required property string kind
                        required property bool expanded
                        required property int hiddenCount

                        objectName: "treeFile"
                        text: hiddenCount > 0 ? i18n("Show more files ({count})").replace("{count}", hiddenCount) : name
                        arrow: kind !== "folder" || hiddenCount > 0 ? "" : expanded ? "arrow-down" : "arrow-right"
                        iconName: hiddenCount > 0 ? "" : ({
                                folder: "folder",
                                link: "emblem-symbolic-link",
                                submodule: "folder-git"
                            })[kind] ?? "text-x-generic"

                        function choose(): void {
                            // The row for more files has the path of its folder.
                            if (hiddenCount === 0) {
                                tree.wanted = path;
                            }
                            tree.currentIndex = index;
                            tree.positionViewAtIndex(index, ListView.Contain);
                            if (hiddenCount === 0 && (kind === "file" || kind === "link")) {
                                view.browser.open(path);
                            }
                        }
                        onClicked: {
                            tree.forceActiveFocus();
                            choose();
                            if (kind === "folder" || hiddenCount > 0) {
                                view.browser.toggle(index);
                            }
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            enabled: row.hiddenCount === 0
                            onTapped: {
                                fileMenu.path = row.path;
                                fileMenu.popup();
                            }
                        }
                    }

                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.gridUnit * 2
                        visible: view.ofCommit && view.browser.onlyChanged && view.browser.hasFiles && !view.browser.hasChanged
                        text: i18n("No files were added or changed")
                    }

                    FileMenu {
                        id: fileMenu

                        path: ""
                        onHistoryRequested: path => view.historyRequested(path)
                    }
                }
            }
            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: view.browser.searchText.trim() !== ""
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    id: found

                    objectName: "foundFiles"
                    model: view.browser.found
                    clip: true
                    reuseItems: true
                    activeFocusOnTab: true
                    currentIndex: view.browser.found.indexOf(view.browser.path)
                    Accessible.name: i18n("Files")

                    function choose(row: int): void {
                        if (count > 0) {
                            view.browser.open(view.browser.found[Math.max(0, Math.min(count - 1, row))]);
                        }
                    }
                    Keys.onUpPressed: choose(currentIndex - 1)
                    Keys.onDownPressed: choose(currentIndex + 1)

                    delegate: Entry {
                        required property string modelData

                        path: modelData
                        text: modelData
                        onClicked: {
                            found.forceActiveFocus();
                            view.browser.open(path);
                        }
                    }

                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.gridUnit * 2
                        visible: found.count === 0
                        text: i18n("No files found")
                    }
                }
            }
        }
    }

    ColumnLayout {
        id: file

        QQC2.SplitView.fillWidth: true
        QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 18
        spacing: 0

        readonly property int buttonDisplay: showActionText && width > Kirigami.Units.gridUnit * 40 ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
        // The content may still be that of the file before.
        readonly property bool isThere: view.browser.path !== "" && view.browser.content.diffPath === view.browser.path

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            Layout.leftMargin: Kirigami.Units.largeSpacing
            visible: view.browser.path !== ""
            spacing: Kirigami.Units.smallSpacing

            ColumnLayout {
                spacing: 0

                QQC2.Label {
                    objectName: "browserPath"
                    Layout.fillWidth: true
                    text: view.browser.path
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    font.bold: true
                }
                RowLayout {
                    spacing: Kirigami.Units.largeSpacing

                    // It comes later, but its place is there from the start.
                    QQC2.Label {
                        objectName: "lastChange"
                        Layout.fillWidth: true
                        text: view.browser.lastChange.subject ?? " "
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                    QQC2.Label {
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 8
                        text: view.browser.lastChange.author ?? ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                    QQC2.Label {
                        text: view.browser.lastChange.time ? formatTime(view.browser.lastChange.time, dateFormat) : ""
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
            QQC2.ToolButton {
                objectName: "showBlame"
                display: file.buttonDisplay
                text: i18n("Blame")
                icon.name: "user"
                checkable: true
                checked: view.browser.showsBlame
                // Only text has lines. The button keeps its place.
                enabled: !file.isThere || (view.browser.content.hasHunks && !view.browser.content.hasImages)
                onClicked: {
                    view.browser.showsBlame = !view.browser.showsBlame;
                    checked = Qt.binding(() => view.browser.showsBlame);
                }

                QQC2.ToolTip.text: i18n("Who changed each line last")
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
            QQC2.ToolButton {
                objectName: "fileHistory"
                display: file.buttonDisplay
                text: i18n("Show History of File")
                icon.name: "view-history"
                onClicked: view.historyRequested(view.browser.path)

                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered && display === QQC2.AbstractButton.IconOnly
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
            visible: view.browser.path !== ""
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Kirigami.Theme.colorSet: Kirigami.Theme.View
            Kirigami.Theme.inherit: false
            color: Kirigami.Theme.backgroundColor

            QQC2.ScrollView {
                anchors.fill: parent
                visible: file.isThere && view.browser.content.hasHunks && !view.browser.content.hasImages
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                Flickable {
                    id: flickable

                    contentWidth: width
                    contentHeight: Math.max(height, content.implicitHeight)
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    BlameColumn {
                        id: blame

                        objectName: "blame"
                        browser: view.browser
                        visible: view.browser.showsBlame
                        // The code needs the most of a narrow window.
                        width: Math.min(Kirigami.Units.gridUnit * 16, Math.round(flickable.width * 0.4))
                        height: content.implicitHeight
                        lineHeight: content.lineHeight
                        seenFrom: Math.max(0, flickable.contentY)
                        seenTo: seenFrom + flickable.height
                        onCommitRequested: hash => view.commitRequested(hash)
                        onFileRequested: (hash, path) => view.fileRequested(hash, path)
                    }
                    SplitDiff {
                        id: content

                        property string shownPath

                        source: view.browser.content
                        contentOnly: true
                        x: blame.visible ? blame.width : 0
                        width: flickable.contentWidth - x
                        height: flickable.contentHeight
                        viewTop: flickable.contentY
                        viewHeight: flickable.height

                        function show(): void {
                            load();
                            // The same file of another branch stays where it is.
                            if (shownPath !== view.browser.content.diffPath) {
                                shownPath = view.browser.content.diffPath;
                                flickable.contentY = 0;
                            }
                        }
                        Component.onCompleted: show()
                        Connections {
                            target: view.browser.content
                            function onDiffChanged(): void {
                                content.show();
                            }
                        }
                        onReloadRequested: load()
                        onRevealRequested: (item, place) => {
                            const y = item.mapToItem(flickable.contentItem, 0, place.y).y;
                            if (y < flickable.contentY) {
                                flickable.contentY = Math.max(0, y);
                            } else if (y + place.height > flickable.contentY + flickable.height) {
                                flickable.contentY = y + place.height - flickable.height;
                            }
                        }
                        onMenuRequested: contentMenu.popup()

                        DiffMenu {
                            id: contentMenu

                            area: content.area
                            hasSigns: false
                            onInsertRequested: text => view.insertRequested(text)
                        }
                    }
                }
            }
            ImageDiff {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                visible: file.isThere && view.browser.content.hasImages
                source: view.browser.content
                contentOnly: true
            }
            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 4
                visible: view.browser.path === "" || (file.isThere && !view.browser.content.hasHunks && !view.browser.content.hasImages)
                text: {
                    if (view.browser.path !== "") {
                        return view.browser.content.diffError || i18n("The file is empty");
                    }
                    return view.browser.hasFiles ? i18n("No file is selected") : view.ofCommit ? i18n("No commit is selected") : i18n("There are no commits yet");
                }
            }
        }
    }
}
