import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Chooses what is shown of a commit: its changes, or all of its files. It is below the branches,
// as in gitg.
RowLayout {
    id: modes

    // In a narrow pane there is only room for the icons.
    readonly property bool showsText: showActionText && width > Kirigami.Units.gridUnit * 12

    spacing: 0

    component ModeButton: QQC2.Button {
        id: mode

        required property bool tree
        required property string description

        // Of the same width, whatever the texts are
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        display: modes.showsText ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
        checkable: true
        checked: history.showsTree === tree
        focusPolicy: Qt.TabFocus
        onClicked: {
            history.showsTree = tree;
            checked = Qt.binding(() => history.showsTree === mode.tree); // the click has replaced it
        }

        QQC2.ToolTip.text: description
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    ModeButton {
        objectName: "showCommitChanges"
        text: i18n("Changes")
        description: i18n("Changes of the commit")
        icon.name: "vcs-diff"
        tree: false
    }
    ModeButton {
        objectName: "showCommitFiles"
        text: i18n("Files")
        description: i18n("All files of the commit")
        icon.name: "folder-symbolic"
        tree: true
    }
}
