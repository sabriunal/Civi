import QtQuick
import org.kde.kirigami as Kirigami

// A button of the toolbar that shows a state. A click only asks for a change of it.
Kirigami.Action {
    id: action

    required property bool active

    signal wanted

    checkable: true
    checked: active
    onTriggered: {
        wanted();
        checked = Qt.binding(() => active); // the click has replaced it
    }
}
