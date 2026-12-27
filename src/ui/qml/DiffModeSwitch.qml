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

    /// Whether there are lines to show
    property bool hasLines: true

    spacing: 0

    QQC2.ToolButton {
        objectName: "openDiffOptions"
        Layout.rightMargin: Kirigami.Units.smallSpacing
        display: QQC2.AbstractButton.IconOnly
        text: i18n("Options for Changes")
        icon.name: "configure"
        highlighted: ignoreWhitespace
        focusPolicy: Qt.TabFocus
        onClicked: {
            options.active = true; // There is a button for each file, but seldom a menu.
            options.item.popup(this, 0, height);
        }

        QQC2.ToolTip.text: ignoreWhitespace ? text + "\n" + i18n("Whitespace is ignored") : text
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

        Loader {
            id: options

            active: false
            sourceComponent: DiffOptionsMenu {}
        }
    }

    QQC2.Button {
        objectName: "unified"
        visible: modes.hasLines
        text: i18n("Unified")
        checkable: true
        checked: !splitDiff
        focusPolicy: Qt.TabFocus
        onClicked: {
            modes.chosen(false);
            checked = Qt.binding(() => !splitDiff);
        }
    }
    QQC2.Button {
        objectName: "split"
        visible: modes.hasLines
        text: i18n("Split")
        checkable: true
        checked: splitDiff
        focusPolicy: Qt.TabFocus
        onClicked: {
            modes.chosen(true);
            checked = Qt.binding(() => splitDiff);
        }
    }
}
