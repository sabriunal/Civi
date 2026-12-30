import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates

// The branches, tags and stashes whose history can be shown. Each kind can be folded.
QQC2.ScrollView {
    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

    ListView {
        id: refs

        objectName: "refs"
        clip: true
        activeFocusOnTab: true
        Accessible.name: i18n("Branches and tags")

        currentIndex: -1
        function follow(): void {
            currentIndex = model.findIndex(ref => !ref.isHeader && ref.id === history.ref);
        }
        function load(): void {
            // A new model would start at the top.
            const y = contentY;
            model = history.refs;
            follow();
            forceLayout();
            contentY = Math.max(originY, Math.min(y, originY + contentHeight - height));
        }
        function step(by: int): void {
            let place = currentIndex + by;
            while (model[place]?.isHeader || model[place]?.isPlaceholder) {
                place += by;
            }
            if (place >= 0 && place < count) {
                history.ref = model[place].id;
            }
        }
        model: []
        Component.onCompleted: load()
        Connections {
            target: history
            function onRefsChanged(): void {
                refs.load();
            }
            function onRefChanged(): void {
                refs.follow();
            }
        }
        Keys.onUpPressed: step(-1)
        Keys.onDownPressed: step(1)

        RefDialog {
            id: dialog
        }
        QQC2.Menu {
            id: menu

            /// Kept, because the list may be another one until something is chosen
            property var ref: ({})

            component RefItem: QQC2.MenuItem {
                /// For which kinds this is
                property list<string> kinds: ["branch", "remote", "tag"]
                property bool offered: true

                // Not the height by `visible`, which is false for all until the menu is open
                readonly property bool shown: offered && kinds.includes(menu.ref.kind)
                visible: shown
                height: shown ? implicitHeight : 0
            }

            objectName: "refMenu"
            RefItem {
                objectName: "switchToRef"
                kinds: ["branch", "remote"]
                text: i18n("Switch to Branch")
                icon.name: "go-jump"
                enabled: !menu.ref.isCurrent
                onTriggered: repository.switchTo(menu.ref.id)
            }
            RefItem {
                objectName: "mergeRef"
                text: i18n("Merge into “{branch}”…").replace("{branch}", () => repository.branch)
                icon.name: "vcs-merge"
                enabled: !menu.ref.isCurrent && repository.branch !== "" && !repository.isMerging && repository.conflictCount === 0
                onTriggered: repository.merge(menu.ref.id)
            }
            RefItem {
                objectName: "popStash"
                kinds: ["stash"]
                text: i18n("Bring Back")
                icon.name: "vcs-stash-pop"
                onTriggered: repository.applyStash(menu.ref.hash, true)
            }
            RefItem {
                kinds: ["stash"]
                text: i18n("Bring Back and Keep in Stash")
                icon.name: "vcs-stash"
                onTriggered: repository.applyStash(menu.ref.hash, false)
            }
            RefItem {
                objectName: "dropStash"
                kinds: ["stash"]
                text: i18n("Delete…")
                icon.name: "edit-delete"
                onTriggered: repository.dropStash(menu.ref.hash, menu.ref.name)
            }
            RefItem {
                text: i18n("New Branch Here…")
                icon.name: "vcs-branch"
                onTriggered: dialog.ask("branch", menu.ref.hash)
            }
            RefItem {
                kinds: ["branch", "remote"]
                text: i18n("New Tag Here…")
                icon.name: "tag-symbolic"
                onTriggered: dialog.ask("tag", menu.ref.hash)
            }
            RefItem {
                text: i18n("Copy Name")
                icon.name: "edit-copy"
                onTriggered: repository.copyText(menu.ref.name)
            }
            RefItem {
                kinds: ["branch"]
                text: i18n("Rename…")
                icon.name: "edit-rename"
                onTriggered: dialog.ask("rename", menu.ref.name)
            }
            RefItem {
                objectName: "deleteRef"
                kinds: ["branch", "tag"]
                text: i18n("Delete…")
                icon.name: "edit-delete"
                enabled: !menu.ref.isCurrent
                onTriggered: repository.deleteRef(menu.ref.id)
            }
            QQC2.MenuSeparator {
                visible: menu.ref.kind !== "stash"
                height: menu.ref.kind !== "stash" ? implicitHeight : 0
            }
            RefItem {
                objectName: "fetchRefs"
                kinds: ["branch", "remote"]
                text: i18n("Fetch")
                icon.name: "download"
                enabled: repository.remotes.length > 0 && !remote.busy
                onTriggered: remote.fetch()
            }
            RefItem {
                objectName: "pullRef"
                kinds: ["branch"]
                offered: menu.ref.isCurrent ?? false
                text: repository.behind > 0 ? i18n("Pull ({count})").replace("{count}", repository.behind) : i18n("Pull")
                icon.name: "vcs-pull"
                enabled: repository.upstream !== "" && !remote.busy && !repository.isMerging && repository.conflictCount === 0
                onTriggered: remote.pull()
            }
            RefItem {
                objectName: "pushRef"
                kinds: ["branch", "tag"]
                text: menu.ref.isCurrent && repository.ahead > 0 ? i18n("Push ({count})…").replace("{count}", repository.ahead) : i18n("Push…")
                icon.name: "vcs-push"
                enabled: repository.remotes.length > 0 && !remote.busy
                onTriggered: remote.push(menu.ref.id)
            }
        }

        QQC2.Menu {
            id: branchesMenu

            objectName: "branchesMenu"
            QQC2.MenuItem {
                objectName: "newBranch"
                text: i18n("New Branch…")
                icon.name: "vcs-branch"
                onTriggered: dialog.ask("branch", "HEAD")
            }
        }
        QQC2.Menu {
            id: remotesMenu

            objectName: "remotesMenu"
            QQC2.MenuItem {
                objectName: "addRemote"
                text: i18n("Add New Remote…")
                icon.name: "list-add"
                onTriggered: dialog.ask("remote", "")
            }
            QQC2.MenuItem {
                objectName: "fetchAll"
                text: i18n("Fetch All Remotes")
                icon.name: "download"
                enabled: repository.remotes.length > 0 && !remote.busy
                onTriggered: remote.fetch()
            }
        }
        QQC2.Menu {
            id: stashMenu

            objectName: "stashMenu"
            QQC2.MenuItem {
                objectName: "stashHere"
                text: i18n("Stash Changes…")
                icon.name: "vcs-stash"
                enabled: repository.fileCount > 0 && repository.hasCommits && repository.conflictCount === 0 && !repository.isMerging
                onTriggered: dialog.ask("stash", "")
            }
        }

        delegate: Delegates.RoundedItemDelegate {
            id: entry

            required property var modelData

            objectName: modelData.isHeader ? "refs-" + modelData.kind : modelData.isPlaceholder ? "empty-" + modelData.kind : ""
            enabled: !modelData.isPlaceholder
            text: modelData.name
            // Only the kinds have one; the others are indented below them instead.
            icon.name: !modelData.isHeader ? "" : modelData.expanded ? "arrow-down" : "arrow-right"
            font.bold: modelData.isHeader
            Accessible.description: modelData.isCurrent ? currentText : ""

            readonly property var headerMenu: ({
                    branch: branchesMenu,
                    remote: remotesMenu,
                    stash: stashMenu
                })[modelData.kind]
            readonly property string currentText: i18n("Current branch: {branch}").replace("{branch}", () => modelData.name)
            highlighted: ListView.isCurrentItem
            onClicked: {
                if (modelData.isHeader) {
                    // Later, because this item goes away with the old list.
                    const kind = modelData.kind;
                    Qt.callLater(() => history.toggleRefs(kind));
                } else {
                    refs.forceActiveFocus();
                    history.ref = modelData.id;
                }
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                enabled: entry.modelData.isHeader ? entry.headerMenu !== undefined : entry.modelData.kind !== ""
                onTapped: {
                    if (entry.modelData.isHeader) {
                        entry.headerMenu.popup();
                        return;
                    }
                    menu.ref = entry.modelData;
                    menu.popup();
                }
            }

            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                Item {
                    // Where the name of a kind starts, and further for what is in it, with a place for the mark
                    Layout.preferredWidth: entry.icon.width + entry.spacing - parent.spacing + (entry.modelData.kind !== "" ? Kirigami.Units.iconSizes.small : 0)
                    Layout.fillHeight: true
                    visible: !entry.modelData.isHeader

                    Kirigami.Icon {
                        objectName: "currentMark"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: Kirigami.Units.iconSizes.small
                        height: width
                        visible: entry.modelData.isCurrent
                        source: "checkmark"
                    }
                }
                Delegates.DefaultContentItem {
                    objectName: "refContent"
                    Layout.fillWidth: true
                    itemDelegate: entry
                }
                QQC2.Label {
                    objectName: "aheadBehind"
                    visible: entry.modelData.isCurrent === true && text !== ""
                    text: [repository.ahead > 0 ? i18n("{count} ahead").replace("{count}", repository.ahead) : "", repository.behind > 0 ? i18n("{count} behind").replace("{count}", repository.behind) : ""].filter(part => part !== "").join(", ")
                    font: Kirigami.Theme.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            QQC2.ToolTip.text: modelData.isCurrent ? currentText : modelData.name
            QQC2.ToolTip.visible: hovered && !modelData.isHeader
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
