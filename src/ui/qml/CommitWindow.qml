import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.config as KConfig
import org.kde.kirigami as Kirigami

// Where the message is written. It has the whole height of the window, and the staged
// changes are beside it, to look at and to copy from. The main window can still be used.
QQC2.ApplicationWindow {
    id: window

    objectName: "commitWindow"
    // Qt takes a window as active while one that belongs to it is, and would run the
    // shortcuts of the main window here, too. It would also always cover that window.
    transientParent: null
    title: repository.branch ? i18n("Commit to {branch}").replace("{branch}", () => repository.branch) : i18n("Commit")
    width: Kirigami.Units.gridUnit * 60
    height: Kirigami.Units.gridUnit * 36
    minimumWidth: Math.max(Kirigami.Units.gridUnit * 30, messageBar.maximumContentWidth + 2 * Kirigami.Units.smallSpacing)
    minimumHeight: Kirigami.Units.gridUnit * 18
    color: Kirigami.Theme.backgroundColor

    KConfig.WindowStateSaver {
        configGroupName: "CommitWindow"
    }

    function open(): void {
        repository.loadPastMessages();
        show();
        raise();
        requestActivate();
        showStaged();
        editor.focusText();
    }

    function insert(text: string): void {
        editor.insert(text);
    }

    // The windows share the selected file, and only the staged ones matter here.
    function showStaged(): void {
        if (!repository.currentIsStaged) {
            repository.selectStaged(0);
        }
    }

    onActiveChanged: {
        if (active) {
            showStaged();
            repository.refresh();
        }
    }

    Connections {
        target: repository
        function onCommitted(): void {
            window.close();
        }
        function onRepositoryChanged(): void {
            window.close();
        }
    }

    Shortcut {
        sequences: [StandardKey.Cancel]
        enabled: !history.visible
        onActivated: window.close()
    }

    // Without room, a button loses its text before it goes to another menu.
    readonly property int actionHint: Kirigami.DisplayHint.KeepVisible | (showActionText ? 0 : Kirigami.DisplayHint.IconOnly)

    Kirigami.Action {
        id: historyAction

        text: i18n("Previous Messages")
        icon.name: "view-history"
        displayHint: window.actionHint
        shortcut: "Ctrl+H"
        enabled: repository.pastMessages.length > 0
        onTriggered: history.open()
    }
    Kirigami.Action {
        id: olderAction

        text: i18n("Earlier Message")
        tooltip: i18n("Previous commit message")
        icon.name: "go-previous"
        shortcut: "Ctrl+Shift+PgUp"
        displayHint: window.actionHint
        enabled: editor.past + 1 < repository.pastMessages.length
        onTriggered: editor.usePast(editor.past + 1)
    }
    Kirigami.Action {
        id: newerAction

        text: i18n("Later Message")
        tooltip: i18n("Next commit message")
        icon.name: "go-next"
        shortcut: "Ctrl+Shift+PgDown"
        displayHint: window.actionHint
        enabled: editor.past >= 0
        onTriggered: editor.usePast(editor.past - 1)
    }
    Kirigami.Action {
        id: spellingAction

        objectName: "spellingAction"
        text: i18n("Check spelling")
        icon.name: "tools-check-spelling"
        displayHint: window.actionHint
        checkable: true
        checked: checkSpelling
        onCheckedChanged: checked => checkSpelling = checked
    }
    Kirigami.Action {
        id: previousFile

        text: i18n("Previous File")
        tooltip: i18n("Previous Staged File")
        icon.name: "go-up"
        shortcut: "Ctrl+PgUp"
        displayHint: window.actionHint
        visible: changesAction.checked
        enabled: repository.stagedCount > 0
        onTriggered: repository.selectStaged(-1)
    }
    Kirigami.Action {
        id: nextFile

        text: i18n("Next File")
        tooltip: i18n("Next Staged File")
        icon.name: "go-down"
        shortcut: "Ctrl+PgDown"
        displayHint: window.actionHint
        visible: changesAction.checked
        enabled: repository.stagedCount > 0
        onTriggered: repository.selectStaged(1)
    }
    Kirigami.Action {
        id: changesAction

        objectName: "changesAction"
        text: i18n("Show Changes")
        icon.name: "view-split-left-right"
        displayHint: window.actionHint
        checkable: true
        checked: showStagedChanges
        onCheckedChanged: checked => showStagedChanges = checked
    }

    header: ColumnLayout {
        spacing: 0

        // Each side gets what its buttons need, so that they keep their text; in two lines if there is no room.
        GridLayout {
            Layout.margins: Kirigami.Units.smallSpacing
            columns: messageBar.maximumContentWidth + changesBar.maximumContentWidth <= window.width - 2 * Kirigami.Units.smallSpacing ? 2 : 1
            columnSpacing: 0
            rowSpacing: 0

            Kirigami.ActionToolBar {
                id: messageBar

                objectName: "messageBar"
                Layout.fillWidth: true
                Layout.preferredWidth: maximumContentWidth
                alignment: Qt.AlignLeft
                actions: [historyAction, olderAction, newerAction, spellingAction]
            }
            Kirigami.ActionToolBar {
                id: changesBar

                objectName: "changesBar"
                Layout.fillWidth: true
                Layout.preferredWidth: maximumContentWidth
                alignment: Qt.AlignRight
                actions: [previousFile, nextFile, changesAction]
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
        }
        // Why the button to commit does nothing
        Kirigami.InlineMessage {
            objectName: "nothingToCommit"
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            position: Kirigami.InlineMessage.Position.Header
            visible: repository.isRead && repository.stagedCount === 0 && repository.conflictCount === 0 && !repository.amend && !repository.isMerging
            text: "<b>" + i18n("There are no changes to commit") + "</b><br>" + (repository.hasCommits ? i18n("Stage changes first, or amend the previous commit to change its message.") : i18n("Stage changes first."))
        }
    }

    MessageHistory {
        id: history

        x: Kirigami.Units.smallSpacing
        y: Kirigami.Units.smallSpacing
        width: Math.min(Kirigami.Units.gridUnit * 28, window.width - Kirigami.Units.gridUnit * 2)
        height: Math.min(Kirigami.Units.gridUnit * 24, window.height - Kirigami.Units.gridUnit * 6)
        onChosen: index => editor.usePast(index)
        onClosed: editor.focusText()
    }

    ErrorMessage {
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: editor.barHeight + Kirigami.Units.largeSpacing
        }
    }

    QQC2.SplitView {
        anchors.fill: parent
        orientation: Qt.Horizontal

        MessageEditor {
            id: editor

            QQC2.SplitView.fillWidth: true
            QQC2.SplitView.minimumWidth: Math.max(Kirigami.Units.gridUnit * 14, editor.minimumWidth)
            onCloseRequested: window.close()
        }

        QQC2.SplitView {
            visible: changesAction.checked
            QQC2.SplitView.preferredWidth: window.width / 2
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 12
            orientation: Qt.Vertical

            FileList {
                objectName: "stagedFiles"
                stagedOnly: true
                QQC2.SplitView.preferredHeight: Kirigami.Units.gridUnit * 9
                QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 4
            }
            DiffView {
                readOnly: true
                onInsertRequested: text => window.insert(text)
                QQC2.SplitView.fillHeight: true
                QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 6
            }
        }
    }
}
