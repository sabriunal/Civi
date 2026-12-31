import QtQuick
import io.github.sabriunal.Civi
import org.kde.kirigami as Kirigami

// The old or the new text of a change, with the numbers of its lines
Item {
    id: half

    required property var source
    /// 0: old, 1: new
    required property int side
    /// The part that can be seen; only there the lines are painted.
    required property real seenFrom
    required property real seenTo
    required property real scrollX
    /// A position whose hunk is marked; -1 for none
    property int mark: -1
    property bool wholeLines: false

    /// It got the focus or a selection, or its menu is wanted.
    signal used
    signal menuRequested
    signal reloadRequested
    signal cursorMoved

    readonly property alias area: area
    readonly property real textWidth: area.implicitWidth
    readonly property real visibleWidth: clip.width

    implicitHeight: area.implicitHeight

    DiffLines {
        y: half.seenFrom
        width: parent.width
        height: half.seenTo - half.seenFrom
        document: area.textDocument
        diff: half.source?.diff ?? ""
        side: half.side
        offset: gutter.offset
        addedColor: Kirigami.Theme.positiveBackgroundColor
        removedColor: Kirigami.Theme.negativeBackgroundColor
        headerColor: Kirigami.Theme.alternateBackgroundColor
        cursor: half.mark
        currentColor: Kirigami.Theme.highlightColor
        selectionStart: area.wholeLines ? area.selectionStart : 0
        selectionEnd: area.wholeLines ? area.selectionEnd : 0
        selectionColor: Kirigami.Theme.highlightColor
        selectedTextColor: Kirigami.Theme.highlightedTextColor
    }
    DiffLines {
        id: gutter

        y: half.seenFrom
        width: metrics.advanceWidth("9") * (Math.max(2, digits) + 2) + 12
        height: half.seenTo - half.seenFrom
        document: area.textDocument
        diff: half.source?.diff ?? ""
        side: half.side
        offset: area.topPadding - half.seenFrom
        numbers: true
        cursor: half.mark
        currentColor: Kirigami.Theme.highlightColor
        selectionStart: area.wholeLines ? area.selectionStart : 0
        selectionEnd: area.wholeLines ? area.selectionEnd : 0
        selectionColor: Kirigami.Theme.highlightColor
        selectedTextColor: Kirigami.Theme.highlightedTextColor
        font: area.font
        color: Kirigami.Theme.disabledTextColor
    }
    FontMetrics {
        id: metrics
        font: area.font
    }

    Item {
        id: clip

        anchors {
            fill: parent
            leftMargin: gutter.width
        }
        clip: true

        DiffArea {
            id: area

            objectName: half.side === 0 ? "diffOld" : "diffNew"
            source: half.source
            side: half.side
            wholeLines: half.wholeLines
            x: -half.scrollX
            width: Math.max(clip.width, implicitWidth)
            onActiveFocusChanged: {
                if (activeFocus) {
                    half.used();
                }
            }
            onHasSelectionChanged: {
                if (hasSelection) {
                    half.used();
                }
            }
            onMenuRequested: {
                half.used();
                half.menuRequested();
            }
            onReloadRequested: half.reloadRequested()
            onCursorRectangleChanged: {
                if (activeFocus) {
                    half.cursorMoved();
                }
            }
        }
    }
}
