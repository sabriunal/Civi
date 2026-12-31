import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// What can be done with a change or with several files, and "Commit…" at the edge, as in gitg. They only have
// text, whatever the toolbar shows, and take another line if there is no room for all of them.
Flow {
    id: view

    required property Kirigami.Action toggleAction
    required property Kirigami.Action discardAction
    required property bool canCommit

    signal commitRequested

    component ActionButton: QQC2.Button {
        visible: action.visible
        display: QQC2.AbstractButton.TextOnly

        QQC2.ToolTip.text: action.tooltip
        QQC2.ToolTip.visible: hovered && action.tooltip !== ""
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    // From the edge on, so that the one used most stays where it is, whatever the others are.
    layoutDirection: Qt.RightToLeft
    spacing: Kirigami.Units.smallSpacing

    QQC2.Button {
        objectName: "openCommit"
        text: i18n("Commit…")
        highlighted: enabled
        enabled: view.canCommit
        onClicked: view.commitRequested()

        QQC2.ToolTip.text: shortcutText("Ctrl+Return")
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
    ActionButton {
        action: view.toggleAction
    }
    ActionButton {
        action: view.discardAction
    }
}
