import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A search field that is only there while it is wanted, or always if it is pinned. Without it, nothing
// is hidden by a search.
RowLayout {
    id: bar

    property bool open: false
    property bool pinned: false
    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property string fieldName

    /// The list below, which gets the focus
    required property Item list

    signal closed

    function show(): void {
        open = true;
        field.forceActiveFocus(Qt.ShortcutFocusReason);
        field.selectAll();
    }

    function close(): void {
        const hadFocus = field.activeFocus;
        open = false;
        field.clear();
        closed();
        if (hadFocus) {
            list.forceActiveFocus();
        }
    }

    Layout.margins: Kirigami.Units.smallSpacing
    spacing: Kirigami.Units.smallSpacing
    visible: open || pinned

    Kirigami.SearchField {
        id: field

        objectName: bar.fieldName
        Layout.fillWidth: true
        // The button in the toolbar has the shortcut, because this field may not be there.
        focusSequences: []
        Keys.onDownPressed: bar.list.forceActiveFocus()
        Keys.onEscapePressed: bar.close()
    }
}
