import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The changed files and what has changed in them, or the history. The message has a window
// of its own.
Kirigami.Page {
    id: page

    required property Kirigami.Action openAction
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
    readonly property bool showsText: showActionText && width > Kirigami.Units.gridUnit * 40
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
            // The menu is the last one, at the right end.
            actions: [commitAction, previousAction, nextAction, historyView.previousFile, historyView.nextFile, pullAction, pushAction, searchAction, changesAction, historyAction, menuAction]
        }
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
        children: [refreshAction, fetchAction, page.openAction, stashAction, remoteAction, submoduleAction, menuSeparator, page.settingsAction, page.aboutAction]
    }
    Kirigami.Action {
        id: menuSeparator

        separator: true
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: page.search.show()
    }

    Kirigami.Action {
        id: commitAction

        text: i18n("Commit…")
        icon.name: "vcs-commit"
        displayHint: page.actionHint
        shortcut: "Ctrl+Return"
        // Without staged files, the previous commit can still be amended.
        enabled: (repository.stagedCount > 0 || repository.hasCommits) && repository.conflictCount === 0
        onTriggered: commitWindow.open()
    }
    Kirigami.Action {
        id: previousAction

        text: i18n("Previous File")
        tooltip: i18n("Previous Staged File")
        icon.name: "go-up"
        shortcut: "Ctrl+PgUp"
        displayHint: page.actionHint
        visible: !page.showsHistory
        enabled: visible && repository.stagedCount > 0
        onTriggered: repository.selectStaged(-1)
    }
    Kirigami.Action {
        id: nextAction

        text: i18n("Next File")
        tooltip: i18n("Next Staged File")
        icon.name: "go-down"
        shortcut: "Ctrl+PgDown"
        displayHint: page.actionHint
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
        enabled: repository.fileCount > 0 && repository.hasCommits && repository.conflictCount === 0 && !repository.isMerging
        onTriggered: stashDialog.ask("stash", "")
    }
    Kirigami.Action {
        id: pullAction

        text: repository.behind > 0 ? i18n("Pull ({count})").replace("{count}", repository.behind) : i18n("Pull")
        tooltip: i18n("Gets the commits of {name} and merges them").replace("{name}", () => repository.upstream)
        icon.name: "vcs-pull"
        displayHint: page.actionHint
        visible: repository.upstream !== ""
        enabled: visible && !remote.busy && !repository.isMerging && repository.conflictCount === 0
        onTriggered: remote.pull()
    }
    Kirigami.Action {
        id: pushAction

        text: repository.ahead > 0 ? i18n("Push ({count})…").replace("{count}", repository.ahead) : i18n("Push…")
        icon.name: "vcs-push"
        displayHint: page.actionHint
        visible: repository.remotes.length > 0
        enabled: visible && !remote.busy && repository.branch !== "" && repository.hasCommits
        onTriggered: remote.pushCurrent()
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
            QQC2.SplitView {
                orientation: Qt.Horizontal

                RefList {
                    QQC2.SplitView.preferredWidth: Kirigami.Units.gridUnit * 13
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 8
                }
                HistoryView {
                    id: historyView

                    QQC2.SplitView.fillWidth: true
                    QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 18

                    actionHint: page.actionHint

                    onInsertRequested: text => page.addToMessage(text)
                }
            }
        }
    }
}
