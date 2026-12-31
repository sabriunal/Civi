import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The name of a group of changed files, as in gitg: staged, unstaged, untracked, or submodules. A click
// on it shows all of their changes. Without files, a note says so.
Column {
    id: view

    /// As FileChange::Group
    required property int group
    /// Whether no file is shown below
    required property bool isEmpty
    /// Whether files may be hidden, so that the button only changes the others
    required property bool filtered
    /// Whether the group has files, shown or not
    required property bool hasFiles

    readonly property bool staged: group === 0

    signal changeRequested

    // Like Kirigami.ListSectionHeader, but without its line
    QQC2.ItemDelegate {
        id: header

        objectName: ["stagedGroup", "unstagedGroup", "untrackedGroup", "submoduleGroup"][view.group]
        width: parent.width
        text: [i18n("Staged"), i18n("Unstaged"), i18n("Untracked"), i18n("Submodules")][view.group]
        hoverEnabled: !view.isEmpty
        activeFocusOnTab: false
        background: Item {}
        topPadding: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing
        Accessible.role: Accessible.Heading
        onClicked: repository.showOverview(view.group)
        Accessible.onPressAction: clicked()

        QQC2.ToolTip.text: i18n("Show all changes of this group")
        QQC2.ToolTip.visible: hovered && !button.hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

        HoverHandler {
            enabled: !view.isEmpty
            cursorShape: Qt.PointingHandCursor
        }

        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing

            Kirigami.Heading {
                Layout.fillWidth: true
                level: 5
                font.weight: Font.Bold
                opacity: 0.75
                text: header.text
                elide: Text.ElideRight
                Accessible.ignored: true
            }
            QQC2.ToolButton {
                id: button

                objectName: ["unstageAll", "stageAll", "stageUntracked", "stageSubmodules"][view.group]
                // What has changed in a submodule is committed there first.
                visible: !view.isEmpty && view.group !== 3
                text: {
                    if (view.filtered) {
                        return view.staged ? i18n("Unstage Matching") : i18n("Stage Matching");
                    }
                    return view.staged ? i18n("Unstage All") : i18n("Stage All");
                }
                icon.name: view.staged ? "value-decrease" : "value-increase"
                onClicked: view.changeRequested()
            }
        }
    }
    QQC2.Label {
        objectName: ["noStagedFiles", "noUnstagedFiles", "noUntrackedFiles", "noSubmodules"][view.group]
        visible: view.isEmpty
        width: parent.width
        leftPadding: Kirigami.Units.gridUnit
        rightPadding: Kirigami.Units.smallSpacing
        bottomPadding: Kirigami.Units.smallSpacing
        text: view.hasFiles ? i18n("No files found") : [i18n("No staged files"), i18n("No unstaged files"), i18n("No untracked files"), i18n("No dirty submodules")][view.group]
        color: Kirigami.Theme.disabledTextColor
        elide: Text.ElideRight
    }
}
