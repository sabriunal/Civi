import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The changed files and what has changed in them, or the history. The message has a window
// of its own.
Kirigami.Page {
    id: page

    required property Kirigami.Action openAction
    required property Kirigami.Action authorAction
    required property Kirigami.Action shortcutsAction
    required property Kirigami.Action settingsAction
    required property Kirigami.Action aboutAction

    objectName: "commitPage"
    title: repository.branch
        ? i18n("{repository} on {branch}").replace("{repository}", () => repository.name).replace("{branch}", () => repository.branch)
        : repository.name
    padding: 0

    required property bool showsHistory
    signal viewRequested(history: bool)
    /// Conflicts are among the changes.
    signal conflictsRequested

    readonly property SearchBar search: showsHistory ? historyView.search : files.search

    // In a narrow window there is only room for the icons.
    readonly property bool showsText: showActionText && width > Kirigami.Units.gridUnit * 32
    // Without room, a button loses its text before it goes to another menu.
    readonly property int actionHint: Kirigami.DisplayHint.KeepVisible | (showsText ? 0 : Kirigami.DisplayHint.IconOnly)

    // All of the toolbar, so that the title can shrink and the way back is beside it
    titleDelegate: RowLayout {
        // The empty toolbar of Kirigami beside this gets nothing.
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: page.width
        spacing: Kirigami.Units.smallSpacing

        QQC2.ToolButton {
            objectName: "backButton"
            display: page.showsText ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
            text: i18n("Back")
            icon.name: "go-previous"
            onClicked: repository.close()

            QQC2.ToolTip.text: i18n("Back to Repositories")
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        Kirigami.Heading {
            Layout.fillWidth: true
            // It gets what the buttons leave.
            Layout.preferredWidth: 0
            Layout.minimumWidth: page.showsText ? Kirigami.Units.gridUnit * 5 : 0
            text: page.title
            textFormat: Text.PlainText
            elide: Text.ElideRight
            maximumLineCount: 1
        }
        Kirigami.ActionToolBar {
            objectName: "toolBar"
            Layout.fillWidth: true
            Layout.preferredWidth: maximumContentWidth
            Layout.maximumWidth: maximumContentWidth
            Layout.minimumWidth: page.showsText ? 0 : maximumContentWidth
            alignment: Qt.AlignRight
            // The menu is the last one, at the right end. Those that only the history has are the
            // first ones, so that the others stay where they are when the view changes.
            actions: [commitDiffAction, commitFilesAction, searchAction, changesAction, historyAction, menuAction]
        }
    }

    // What is shown of a commit. With less room, these lose their text first.
    readonly property int modeHint: actionHint | (width > Kirigami.Units.gridUnit * 48 ? 0 : Kirigami.DisplayHint.IconOnly)
    HeaderAction {
        id: commitDiffAction

        objectName: "showCommitChanges"
        text: i18n("Diff")
        tooltip: i18n("Changes of the commit")
        icon.name: "format-text-code"
        visible: page.showsHistory
        displayHint: page.modeHint
        active: !history.showsTree
        onWanted: history.showsTree = false
    }
    HeaderAction {
        id: commitFilesAction

        objectName: "showCommitFiles"
        text: i18n("Files")
        tooltip: i18n("All files of the commit")
        icon.name: "folder-symbolic"
        visible: page.showsHistory
        displayHint: page.modeHint
        active: history.showsTree
        onWanted: history.showsTree = true
    }
    HeaderAction {
        id: searchAction

        objectName: "searchButton"
        text: i18n("Search")
        tooltip: page.showsHistory ? i18n("Search commits") : i18n("Filter files")
        icon.name: "search"
        displayHint: page.actionHint
        active: page.search.open
        onWanted: page.search.open ? page.search.close() : page.search.show()
    }
    HeaderAction {
        id: changesAction

        objectName: "showChanges"
        text: i18n("Changes")
        icon.name: "vcs-diff"
        displayHint: page.actionHint
        active: !page.showsHistory
        onWanted: page.viewRequested(false)
    }
    HeaderAction {
        id: historyAction

        objectName: "showHistory"
        text: i18n("History")
        icon.name: "view-history"
        displayHint: page.actionHint
        active: page.showsHistory
        onWanted: page.viewRequested(true)
    }
    // Not the menu that Kirigami makes of what has no room, because that one cannot have a text.
    Kirigami.Action {
        id: menuAction

        objectName: "menuButton"
        text: i18n("Menu")
        icon.name: "application-menu"
        displayHint: page.actionHint | Kirigami.DisplayHint.HideChildIndicator
        children: [refreshAction, fetchAction, folderAction, page.openAction, stashAction, remoteAction, submoduleAction, page.authorAction, menuSeparator, page.settingsAction, page.shortcutsAction, page.aboutAction]
    }
    Kirigami.Action {
        id: menuSeparator

        separator: true
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: page.search.show()
    }

    // Without staged files, the previous commit can still be amended.
    readonly property bool canCommit: (repository.stagedCount > 0 || repository.hasCommits) && repository.conflictCount === 0
    Shortcut {
        id: commitShortcut

        sequence: "Ctrl+Return"
        enabled: page.canCommit
        onActivated: commitWindow.open()
    }
    Shortcut {
        sequence: "Ctrl+PgUp"
        enabled: !page.showsHistory && repository.stagedCount > 0
        onActivated: repository.selectStaged(-1)
    }
    Shortcut {
        sequence: "Ctrl+PgDown"
        enabled: !page.showsHistory && repository.stagedCount > 0
        onActivated: repository.selectStaged(1)
    }

    Kirigami.Action {
        id: refreshAction

        text: i18n("Refresh")
        icon.name: "view-refresh"
        shortcut: StandardKey.Refresh
        onTriggered: repository.refresh()
    }
    Kirigami.Action {
        id: folderAction

        objectName: "folderAction"
        text: i18n("Open in File Manager")
        icon.name: "folder-symbolic"
        onTriggered: repository.openFolder()
    }
    Kirigami.Action {
        id: stashAction

        text: i18n("Stash Changes…")
        icon.name: "vcs-stash"
        enabled: repository.fileCount > 0 && repository.hasCommits && repository.conflictCount === 0 && !repository.isMerging
        onTriggered: stashDialog.ask("stash", "")
    }
    Kirigami.Action {
        id: fetchAction

        text: i18n("Fetch")
        tooltip: i18n("Gets what is new in all remotes, but changes no branch of yours")
        icon.name: "download"
        visible: repository.remotes.length > 0
        enabled: visible && !remote.busy
        onTriggered: remote.fetch()
    }
    Kirigami.Action {
        id: remoteAction

        text: i18n("Remote Repositories…")
        icon.name: "network-connect"
        onTriggered: remotesDialog.open()
    }
    Kirigami.Action {
        id: submoduleAction

        text: i18n("Submodules…")
        icon.name: "folder-git"
        visible: repository.hasSubmodules
        onTriggered: submodulesDialog.open()
    }
    SubmodulesDialog {
        id: submodulesDialog
    }
    RemotesDialog {
        id: remotesDialog

        onAddRequested: stashDialog.ask("remote", "")
        onChangeRequested: (name, url) => stashDialog.changeAddress(name, url)
    }
    RefDialog {
        id: stashDialog

        objectName: "stashDialog"
    }
    Connections {
        target: repository
        function onDiscardRequested(title: string, question: string, action: string, icon: string): void {
            discardDialog.actionIcon = icon;
            discardDialog.title = title;
            discardDialog.action = action;
            discardDialog.subtitle = question;
            discardDialog.open();
        }
        function onConflicted(): void {
            page.conflictsRequested();
        }
    }
    Kirigami.PromptDialog {
        id: discardDialog

        objectName: "discardDialog"
        property string action
        property string actionIcon

        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: discardDialog.action
            icon.name: discardDialog.actionIcon
            onTriggered: {
                repository.confirmDiscard();
                discardDialog.close();
            }
        }
        onRejected: repository.cancelDiscard()
    }

    CommitWindow {
        id: commitWindow
    }

    function addToMessage(text: string): void {
        commitWindow.open();
        commitWindow.insert(text);
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        ConflictMessage {
            Layout.fillWidth: true
            onCommitRequested: commitWindow.open()
        }
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: page.showsHistory ? 1 : 0

            QQC2.SplitView {
                orientation: Qt.Horizontal

                ColumnLayout {
                    QQC2.SplitView.preferredWidth: Kirigami.Units.gridUnit * 17
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 10
                    spacing: 0

                    FileList {
                        id: files

                        objectName: "allFiles"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        onInsertRequested: text => page.addToMessage(text)
                    }
                    Kirigami.Separator {
                        Layout.fillWidth: true
                    }
                    QQC2.Button {
                        objectName: "openCommit"
                        Layout.fillWidth: true
                        Layout.margins: Kirigami.Units.smallSpacing
                        text: i18n("Commit…")
                        icon.name: "vcs-commit"
                        enabled: page.canCommit
                        onClicked: commitWindow.open()

                        QQC2.ToolTip.text: commitShortcut.nativeText
                        QQC2.ToolTip.visible: hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                    }
                }
                DiffView {
                    QQC2.SplitView.fillWidth: true
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 18
                    onInsertRequested: text => page.addToMessage(text)
                }
            }
            QQC2.SplitView {
                orientation: Qt.Horizontal

                RefList {
                    QQC2.SplitView.preferredWidth: Kirigami.Units.gridUnit * 14
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 8
                }
                HistoryView {
                    id: historyView

                    QQC2.SplitView.fillWidth: true
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 18

                    onInsertRequested: text => page.addToMessage(text)
                }
            }
        }
    }
}
