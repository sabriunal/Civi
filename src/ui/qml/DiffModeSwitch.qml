import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

// Chooses how all changes are shown: as one text, or the old one beside the new one.
RowLayout {
    id: modes

    /// The mode is only changed by who uses this, who may want to keep the place.
    signal chosen(split: bool)

    spacing: 0

    QQC2.Button {
        objectName: "unified"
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
