import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The changed files and what has changed in them, or the history. The message has a window
// of its own.
Kirigami.Page {
    id: page

    required property Kirigami.Action openAction

    objectName: "commitPage"
    title: repository.branch
        ? i18n("{repository} on {branch}").replace("{repository}", () => repository.name).replace("{branch}", () => repository.branch)
        : repository.name
    padding: 0

    required property bool showsHistory
    signal viewRequested(history: bool)

    readonly property SearchBar search: showsHistory ? historyView.search : files.search

    // All of the toolbar, because Kirigami has no place to the right of the menu. There are the
    // search and the views, as in gitg.
    titleDelegate: RowLayout {
        // The empty toolbar of Kirigami beside this gets nothing.
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: page.width
        spacing: Kirigami.Units.smallSpacing

        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 5
            Layout.leftMargin: Kirigami.Units.largeSpacing
            text: page.title
            textFormat: Text.PlainText
            elide: Text.ElideRight
            maximumLineCount: 1
        }
        Kirigami.ActionToolBar {
            Layout.fillWidth: true
            Layout.preferredWidth: maximumContentWidth
            Layout.maximumWidth: maximumContentWidth
            alignment: Qt.AlignRight
            actions: [commitAction, previousAction, nextAction, historyView.previousFile, historyView.nextFile, pullAction, pushAction, refreshAction, fetchAction, page.openAction, stashAction, remoteAction, submoduleAction, closeAction]
        }
        HeaderButton {
            objectName: "searchButton"
            text: page.showsHistory ? i18n("Search commits") : i18n("Filter files")
            icon.name: "search"
            active: page.search.open
            onWanted: page.search.open ? page.search.close() : page.search.show()
        }
        HeaderButton {
            objectName: "showChanges"
            text: i18n("Changes")
            icon.name: "vcs-diff"
            active: !page.showsHistory
            onWanted: page.viewRequested(false)
        }
        HeaderButton {
            objectName: "showHistory"
            text: i18n("History")
            icon.name: "view-history"
            active: page.showsHistory
            onWanted: page.viewRequested(true)
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: page.search.show()
    }

    Kirigami.Action {
        id: commitAction

        text: i18n("Commit…")
        icon.name: "vcs-commit"
        shortcut: "Ctrl+Return"
        // Without staged files, the previous commit can still be amended.
        enabled: (repository.stagedCount > 0 || repository.hasCommits) && repository.conflictCount === 0
        onTriggered: commitWindow.open()
    }
    Kirigami.Action {
        id: previousAction

        text: i18n("Previous Staged File")
        icon.name: "go-up"
        shortcut: "Ctrl+PgUp"
        displayHint: Kirigami.DisplayHint.IconOnly
        visible: !page.showsHistory
        enabled: visible && repository.stagedCount > 0
        onTriggered: repository.selectStaged(-1)
    }
    Kirigami.Action {
        id: nextAction

        text: i18n("Next Staged File")
        icon.name: "go-down"
        shortcut: "Ctrl+PgDown"
        displayHint: Kirigami.DisplayHint.IconOnly
        visible: !page.showsHistory
        enabled: visible && repository.stagedCount > 0
        onTriggered: repository.selectStaged(1)
    }
    Kirigami.Action {
        id: refreshAction

        text: i18n("Refresh")
        icon.name: "view-refresh"
        shortcut: StandardKey.Refresh
        onTriggered: repository.refresh()
    }
    Kirigami.Action {
        id: stashAction

        text: i18n("Stash Changes…")
        icon.name: "vcs-stash"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        enabled: repository.fileCount > 0 && repository.hasCommits && repository.conflictCount === 0 && !repository.isMerging
        onTriggered: stashDialog.ask("stash", "")
    }
    Kirigami.Action {
        id: pullAction

        text: repository.behind > 0 ? i18n("Pull ({count})").replace("{count}", repository.behind) : i18n("Pull")
        tooltip: i18n("Gets the commits of {name} and merges them").replace("{name}", () => repository.upstream)
        icon.name: "vcs-pull"
        visible: repository.upstream !== ""
        enabled: visible && !remote.busy && !repository.isMerging && repository.conflictCount === 0
        onTriggered: remote.pull()
    }
    Kirigami.Action {
        id: pushAction

        text: repository.ahead > 0 ? i18n("Push ({count})…").replace("{count}", repository.ahead) : i18n("Push…")
        icon.name: "vcs-push"
        visible: repository.remotes.length > 0
        enabled: visible && !remote.busy && repository.branch !== "" && repository.hasCommits
        onTriggered: remote.pushCurrent()
    }
    Kirigami.Action {
        id: fetchAction

        text: i18n("Fetch")
        tooltip: i18n("Gets what is new in all remotes, but changes no branch of yours")
        icon.name: "download"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        visible: repository.remotes.length > 0
        enabled: visible && !remote.busy
        onTriggered: remote.fetch()
    }
    Kirigami.Action {
        id: remoteAction

        text: i18n("Remote Repositories…")
        icon.name: "network-connect"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: remotesDialog.open()
    }
    Kirigami.Action {
        id: submoduleAction

        text: i18n("Submodules…")
        icon.name: "folder-git"
        displayHint: Kirigami.DisplayHint.AlwaysHide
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
    Kirigami.Action {
        id: closeAction

        text: i18n("Close Repository")
        icon.name: "window-close"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: repository.close()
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
            page.viewRequested(false);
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

                FileList {
                    id: files

                    objectName: "allFiles"
                    QQC2.SplitView.preferredWidth: Kirigami.Units.gridUnit * 17
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 10
                    onInsertRequested: text => page.addToMessage(text)
                }
                DiffView {
                    QQC2.SplitView.fillWidth: true
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 18
                    onInsertRequested: text => page.addToMessage(text)
                }
            }
            HistoryView {
                id: historyView

                onInsertRequested: text => page.addToMessage(text)
            }
        }
    }
}
