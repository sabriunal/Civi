import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Chooses how all changes are shown: as one text, or the old one beside the new one, and more
// in a menu.
RowLayout {
    id: modes

    /// The mode is only changed by who uses this, who may want to keep the place.
    signal chosen(split: bool)

    /// The mode that is chosen now
    property bool showsSplit: splitDiff
    /// Whether there are lines to show
    property bool hasLines: true
    property bool showsText: showActionText

    spacing: 0

    QQC2.ToolButton {
        objectName: "openDiffOptions"
        Layout.rightMargin: Kirigami.Units.smallSpacing
        display: modes.showsText ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
        text: i18n("Options")
        icon.name: "configure"
        highlighted: ignoreWhitespace
        focusPolicy: Qt.TabFocus
        onClicked: {
            options.active = true; // There is a button for each file, but seldom a menu.
            options.item.popup(this, 0, height);
        }

        QQC2.ToolTip.text: i18n("Options for Changes") + (ignoreWhitespace ? "\n" + i18n("Whitespace is ignored") : "")
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

        Loader {
            id: options

            active: false
            sourceComponent: DiffOptionsMenu {}
        }
    }

    component ModeButton: QQC2.Button {
        id: mode

        required property bool split

        visible: modes.hasLines
        display: modes.showsText ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
        checkable: true
        checked: modes.showsSplit === split
        focusPolicy: Qt.TabFocus
        onClicked: {
            modes.chosen(split);
            checked = Qt.binding(() => modes.showsSplit === mode.split);
        }

        QQC2.ToolTip.text: text
        QQC2.ToolTip.visible: hovered && display === QQC2.AbstractButton.IconOnly
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    ModeButton {
        objectName: "unified"
        text: i18n("Unified")
        icon.name: "format-justify-fill"
        split: false
    }
    ModeButton {
        objectName: "split"
        text: i18n("Split")
        icon.name: "view-dual-symbolic"
        split: true
    }
}
