import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The changes of several files, those selected or all of a group, one below the other. Parts of them are staged
// in DiffView, which shows the file that is selected in the list.
ColumnLayout {
    id: view

    signal historyRequested(path: string)
    signal commitRequested

    property bool canCommit: false
    /// The list with the files that the buttons are about
    required property FileList fileList
    readonly property bool staged: fileList.chosen.length > 0 && repository.isStaged(fileList.chosen[0])
    /// Only files with this in their path are shown, as in the list.
    property string filter: ""

    readonly property int shown: repository.overview

    objectName: "changesOverview"
    spacing: 0
    onShownChanged: changes.goToTop()

    QQC2.Label {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        text: [i18n("All staged changes"), i18n("All unstaged changes"), i18n("All untracked files"), i18n("All submodules with changed files"),
            i18n("{count} selected files").replace("{count}", view.fileList.chosen.length)][view.shown] ?? ""
        elide: Text.ElideRight
    }
    Kirigami.Separator {
        Layout.fillWidth: true
    }
    FileChanges {
        id: changes

        Layout.fillWidth: true
        Layout.fillHeight: true
        model: repository.overviewFiles
        filter: view.filter
        hiddenFiles: repository.overviewHidden
        onExpandRequested: (index, expand) => repository.setOverviewExpanded(index, expand)
        onHistoryRequested: path => view.historyRequested(path)
        onMoreRequested: repository.showMoreOverview()
    }
    Kirigami.Separator {
        Layout.fillWidth: true
    }
    Kirigami.Action {
        id: changeAction

        text: view.staged ? i18n("Unstage Selection") : i18n("Stage Selection")
        icon.name: view.staged ? "value-decrease" : "value-increase"
        shortcut: "Ctrl+Shift+S"
        enabled: view.visible && repository.canChangeAny(view.fileList.chosen)
        tooltip: i18n("The selected files")
        onTriggered: view.fileList.changeChosen()
    }
    Kirigami.Action {
        id: undoAction

        text: i18n("Discard Selection…")
        icon.name: "edit-undo"
        visible: !view.staged && repository.canDiscardAny(view.fileList.chosen)
        tooltip: i18n("The selected files")
        onTriggered: repository.discardFiles(view.fileList.chosen)
    }
    // As below a single change
    ChangeButtons {
        objectName: "overviewButtons"
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        toggleAction: changeAction
        discardAction: undoAction
        canCommit: view.canCommit
        onCommitRequested: view.commitRequested()
    }
}
