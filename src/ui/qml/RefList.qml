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
                text: i18n("Checkout")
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
                text: i18n("Create Branch…")
                icon.name: "vcs-branch"
                onTriggered: dialog.ask("branch", menu.ref.hash)
            }
            RefItem {
                objectName: "setUpstream"
                kinds: ["branch"]
                text: i18n("Set Upstream Branch…")
                icon.name: "vcs-branch"
                enabled: (menu.ref.upstream ?? "") !== "" || history.remoteBranches.length > 0
                onTriggered: dialog.chooseUpstream(menu.ref.name, menu.ref.upstream)
            }
            RefItem {
                kinds: ["branch", "remote"]
                text: i18n("Create Tag…")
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
            RefItem {
                objectName: "deleteRemoteBranch"
                kinds: ["remote"]
                text: i18n("Delete…")
                icon.name: "edit-delete"
                // Nothing can be deleted there if only branches are left of the remote.
                enabled: !remote.busy && repository.remotes.some(remote => remote.name === menu.ref.remote)
                onTriggered: remote.deleteBranch(menu.ref.id)
            }
            QQC2.MenuSeparator {
                visible: menu.ref.kind !== "stash"
                height: menu.ref.kind !== "stash" ? implicitHeight : 0
            }
            RefItem {
                objectName: "fetchRefs"
                kinds: ["branch", "remote"]
                readonly property string from: menu.ref.fetchedFrom ?? ""
                text: from === "" ? i18n("Fetch All Remotes") : i18n("Fetch from {remote}").replace("{remote}", () => from)
                icon.name: "download"
                enabled: repository.remotes.length > 0 && !remote.busy
                onTriggered: remote.fetch(from)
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
            QQC2.MenuSeparator {
                visible: menu.ref.kind !== "stash"
                height: menu.ref.kind !== "stash" ? implicitHeight : 0
            }
            RefItem {
                objectName: "mainline"
                text: i18n("Mainline")
                checkable: true
                checked: menu.ref.isMainline === true
                onTriggered: {
                    repository.setMainline(menu.ref.id, menu.ref.isMainline !== true);
                    checked = Qt.binding(() => menu.ref.isMainline === true); // A click has replaced it.
                }

                QQC2.ToolTip.text: i18n("Always show this line in the history, at the left")
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }

        QQC2.Menu {
            id: branchesMenu

            objectName: "branchesMenu"
            QQC2.MenuItem {
                objectName: "newBranch"
                text: i18n("Create Branch…")
                icon.name: "vcs-branch"
                onTriggered: dialog.ask("branch", "HEAD")
            }
        }
        QQC2.Menu {
            id: remotesMenu

            objectName: "remotesMenu"
            QQC2.MenuItem {
                objectName: "addRemote"
                text: i18n("Add a New Remote…")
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
            id: remoteMenu

            property string name
            /// Undefined if only branches are left of it
            readonly property var known: repository.remotes.find(remote => remote.name === name)

            objectName: "remoteMenu"
            QQC2.MenuItem {
                objectName: "fetchRemote"
                text: i18n("Fetch from {remote}").replace("{remote}", () => remoteMenu.name)
                icon.name: "download"
                enabled: remoteMenu.known !== undefined && !remote.busy
                onTriggered: remote.fetch(remoteMenu.name)
            }
            QQC2.MenuItem {
                objectName: "changeRemoteAddress"
                text: i18n("Change Address…")
                icon.name: "document-edit"
                enabled: remoteMenu.known !== undefined && !remote.busy
                onTriggered: dialog.changeAddress(remoteMenu.name, remoteMenu.known.url)
            }
            QQC2.MenuItem {
                objectName: "removeThisRemote"
                text: i18n("Remove Remote…")
                icon.name: "edit-delete"
                enabled: remoteMenu.known !== undefined && !remote.busy
                onTriggered: repository.removeRemote(remoteMenu.name)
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

            /// Whether this is a remote, or in one
            readonly property bool isInRemote: (modelData.remote ?? "") !== ""
            readonly property bool isRemote: modelData.isHeader && isInRemote
            readonly property bool isDefaultRemote: isRemote && modelData.remote === "origin"
            readonly property string arrow: modelData.expanded ? "arrow-down" : "arrow-right"

            objectName: modelData.isHeader ? "refs-" + modelData.fold : modelData.isPlaceholder ? "empty-" + modelData.kind : ""
            enabled: !modelData.isPlaceholder
            text: modelData.label ?? modelData.name
            // Only the kinds and remotes have one; the others are indented below them instead.
            icon.name: modelData.isHeader && !isRemote ? arrow : ""
            font.bold: modelData.isHeader
            Accessible.description: modelData.isCurrent ? currentText : isDefaultRemote ? defaultText : ""

            readonly property var headerMenu: ({
                    branch: branchesMenu,
                    remote: remotesMenu,
                    stash: stashMenu
                })[modelData.kind]
            readonly property string currentText: i18n("Current branch: {branch}").replace("{branch}", () => modelData.name)
            readonly property string defaultText: i18n("Main remote")
            highlighted: ListView.isCurrentItem
            onClicked: {
                if (modelData.isHeader) {
                    // Later, because this item goes away with the old list.
                    const fold = modelData.fold;
                    Qt.callLater(() => history.toggleRefs(fold));
                } else {
                    refs.forceActiveFocus();
                    history.ref = modelData.id;
                }
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                enabled: entry.modelData.isHeader ? entry.headerMenu !== undefined : entry.modelData.kind !== ""
                onTapped: {
                    if (entry.isRemote) {
                        remoteMenu.name = entry.modelData.remote;
                        remoteMenu.popup();
                        return;
                    }
                    if (entry.modelData.isHeader) {
                        entry.headerMenu.popup();
                        return;
                    }
                    menu.ref = entry.modelData;
                    menu.popup();
                }
            }

            contentItem: RowLayout {
                id: content

                /// How far the name of a kind is from the start, because of its arrow
                readonly property real step: entry.icon.width + entry.spacing - spacing

                spacing: Kirigami.Units.smallSpacing

                Item {
                    // Where the name of a kind starts, and further for what is in it, with a place for the mark
                    Layout.preferredWidth: content.step + (entry.isInRemote && !entry.isRemote ? content.step + content.spacing : 0) + (entry.modelData.kind !== "" && !entry.isRemote ? Kirigami.Units.iconSizes.small : 0)
                    Layout.fillHeight: true
                    visible: !entry.modelData.isHeader || entry.isRemote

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
                Kirigami.Icon {
                    Layout.preferredWidth: entry.icon.width
                    Layout.preferredHeight: entry.icon.height
                    visible: entry.isRemote
                    source: entry.arrow
                }
                Kirigami.Icon {
                    objectName: "defaultRemote"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    visible: entry.isDefaultRemote
                    source: "checkmark"
                }
                Delegates.DefaultContentItem {
                    objectName: "refContent"
                    Layout.fillWidth: !addButton.visible
                    itemDelegate: entry
                }
                QQC2.ToolButton {
                    id: addButton

                    objectName: "addRemoteButton"
                    // The row stays as high as the others.
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    visible: entry.modelData.isHeader && entry.modelData.fold === "remote"
                    display: QQC2.AbstractButton.IconOnly
                    text: i18n("Add a New Remote…")
                    icon.name: "list-add"
                    onClicked: dialog.ask("remote", "")

                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                Item {
                    Layout.fillWidth: true
                    visible: addButton.visible
                }
                QQC2.Label {
                    objectName: "aheadBehind"
                    visible: entry.modelData.isCurrent === true && text !== ""
                    text: [repository.ahead > 0 ? i18n("{count} ahead").replace("{count}", repository.ahead) : "", repository.behind > 0 ? i18n("{count} behind").replace("{count}", repository.behind) : ""].filter(part => part !== "").join(", ")
                    font: Kirigami.Theme.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            QQC2.ToolTip.text: modelData.isCurrent ? currentText : isDefaultRemote ? defaultText : modelData.name
            QQC2.ToolTip.visible: hovered && (!modelData.isHeader || isDefaultRemote)
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
