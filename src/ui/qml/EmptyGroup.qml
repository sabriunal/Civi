import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// Stands for the staged or the unstaged files if there are none, as in gitg.
Column {
    id: empty

    required property bool staged
    /// Whether there are files that the filter hides
    required property bool filtered

    FileGroup {
        width: parent.width
        staged: empty.staged
        hasFiles: false
    }
    QQC2.Label {
        objectName: empty.staged ? "noStagedFiles" : "noUnstagedFiles"
        width: parent.width
        leftPadding: Kirigami.Units.gridUnit
        rightPadding: Kirigami.Units.smallSpacing
        bottomPadding: Kirigami.Units.smallSpacing
        text: empty.filtered ? i18n("No files found") : empty.staged ? i18n("No staged files") : i18n("No unstaged files")
        color: Kirigami.Theme.disabledTextColor
        elide: Text.ElideRight
    }
}
