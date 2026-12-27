import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// The changed files and what has changed in them. The message has a window of its own.
Kirigami.Page {
    id: page

    required property Kirigami.Action openAction
    required property Kirigami.Action aboutAction

    objectName: "commitPage"
    title: repository.branch
        ? i18n("{repository} on {branch}").replace("{repository}", () => repository.name).replace("{branch}", () => repository.branch)
        : repository.name
    padding: 0

    // A list with ids of others cannot also define actions.
    actions: [commitAction, previousAction, nextAction, refreshAction, openAction, closeAction, aboutAction]

    Kirigami.Action {
        id: commitAction

        text: i18n("Commit…")
        icon.name: "vcs-commit"
        shortcut: "Ctrl+Return"
        // Without staged files, the previous commit can still be amended.
        enabled: repository.stagedCount > 0 || repository.hasCommits
        onTriggered: commitWindow.open()
    }
    Kirigami.Action {
        id: previousAction

        text: i18n("Previous Staged File")
        icon.name: "go-up"
        shortcut: "Ctrl+PgUp"
        displayHint: Kirigami.DisplayHint.IconOnly
        enabled: repository.stagedCount > 0
        onTriggered: repository.selectStaged(-1)
    }
    Kirigami.Action {
        id: nextAction

        text: i18n("Next Staged File")
        icon.name: "go-down"
        shortcut: "Ctrl+PgDown"
        displayHint: Kirigami.DisplayHint.IconOnly
        enabled: repository.stagedCount > 0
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
        id: closeAction

        text: i18n("Close Repository")
        icon.name: "window-close"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: repository.close()
    }

    Connections {
        target: repository
        function onDiscardRequested(question: string): void {
            discardDialog.subtitle = question;
            discardDialog.open();
        }
    }
    Kirigami.PromptDialog {
        id: discardDialog

        objectName: "discardDialog"
        title: i18n("Discard changes")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18n("Discard")
            icon.name: "edit-delete"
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

    QQC2.SplitView {
        anchors.fill: parent
        orientation: Qt.Horizontal

        FileList {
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
}
