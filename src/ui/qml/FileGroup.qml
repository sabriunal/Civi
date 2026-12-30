import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// The name above the staged or the unstaged files. A click on it shows all of their changes.
Kirigami.ListSectionHeader {
    id: group

    required property bool staged
    /// Whether files are hidden, so that the button only changes the others
    property bool filtered: false
    property bool hasFiles: true

    signal changeRequested

    objectName: staged ? "stagedGroup" : "unstagedGroup"
    text: staged ? i18n("Staged") : i18n("Unstaged")
    hoverEnabled: hasFiles
    onClicked: repository.showOverview(staged)
    Accessible.onPressAction: clicked()

    QQC2.ToolTip.text: staged ? i18n("Show all staged changes") : i18n("Show all unstaged changes")
    QQC2.ToolTip.visible: hovered && !button.hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    HoverHandler {
        enabled: group.hasFiles
        cursorShape: Qt.PointingHandCursor
    }

    QQC2.ToolButton {
        id: button

        objectName: group.staged ? "unstageAll" : "stageAll"
        visible: group.hasFiles
        text: {
            if (group.filtered) {
                return group.staged ? i18n("Unstage Matching") : i18n("Stage Matching");
            }
            return group.staged ? i18n("Unstage All") : i18n("Stage All");
        }
        icon.name: group.staged ? "value-decrease" : "value-increase"
        onClicked: group.changeRequested()
    }
}
