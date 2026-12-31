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

    /// Whether the arrow keys choose another result while the field keeps the focus, and Return opens it
    property bool choosesResults: false

    signal closed
    /// The current entry of the list is wanted.
    signal chosen

    function show(): void {
        open = true;
        field.forceActiveFocus(Qt.ShortcutFocusReason);
        field.selectAll();
    }

    function choose(event: var): void {
        event.accepted = choosesResults;
        if (choosesResults && list.count > 0) {
            chosen();
        }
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
        Keys.onDownPressed: {
            if (bar.choosesResults) {
                bar.list.incrementCurrentIndex();
            } else {
                bar.list.forceActiveFocus();
            }
        }
        Keys.onUpPressed: event => {
            event.accepted = bar.choosesResults;
            if (bar.choosesResults) {
                bar.list.decrementCurrentIndex();
            }
        }
        // Not the signal "accepted", which also comes while one writes
        Keys.onReturnPressed: event => bar.choose(event)
        Keys.onEnterPressed: event => bar.choose(event)
        Keys.onEscapePressed: bar.close()
    }
}
