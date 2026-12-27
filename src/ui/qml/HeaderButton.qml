import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// A button at the end of the toolbar that shows a state. A click only asks for a change of it.
QQC2.ToolButton {
    id: button

    required property bool active

    signal wanted

    display: QQC2.AbstractButton.IconOnly
    checkable: true
    checked: active
    onClicked: {
        wanted();
        checked = Qt.binding(() => active); // the click has replaced it
    }

    QQC2.ToolTip.text: text
    QQC2.ToolTip.visible: hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
}
