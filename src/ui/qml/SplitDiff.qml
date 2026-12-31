import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// The old text of a change beside the new one. Lines that belong together have the same
// height, so long lines are not wrapped; both sides scroll sideways together. Who uses this
// scrolls it up and down.
Item {
    id: split

    /// A DiffSource
    required property var source
    /// What can be seen of this item
    property real viewTop: 0
    property real viewHeight: 0
    property bool marksHunk: false
    /// As in DiffArea
    property bool wholeLines: false
    /// Shows only the new text, without the header of the hunk. This is for FileDiff::setContent().
    property bool contentOnly: false
    /// As in DiffHighlighter::evenLines()
    readonly property real lineHeight: Math.ceil(metrics.lineSpacing)
    readonly property real hiddenTop: contentOnly ? lineHeight + newSide.area.topPadding : 0

    /// The side that was used last. Only one has a selection.
    property int side: 1
    readonly property DiffArea area: side === 0 ? oldSide.area : newSide.area

    signal menuRequested
    signal reloadRequested
    signal revealRequested(item: Item, place: rect)

    readonly property real seenFrom: Math.max(0, Math.min(height, viewTop))
    readonly property real seenTo: Math.max(seenFrom, Math.min(height, viewTop + viewHeight))
    readonly property real textWidth: Math.max(oldSide.textWidth, newSide.textWidth)
    readonly property real shownWidth: newSide.visibleWidth
    property real scrollX: 0

    implicitHeight: Math.max(oldSide.implicitHeight, newSide.implicitHeight) - hiddenTop + (bar.visible ? bar.height : 0)

    onTextWidthChanged: scrollTo(scrollX)
    onShownWidthChanged: scrollTo(scrollX)

    function load(): void {
        if (!contentOnly) {
            oldSide.area.load();
        }
        newSide.area.load();
        scrollX = 0;
    }

    clip: contentOnly

    FontMetrics {
        id: metrics
        font: newSide.area.font
    }

    function scrollTo(x: real): void {
        scrollX = Math.max(0, Math.min(x, textWidth - shownWidth));
    }

    function markOf(half: int): int {
        if (!marksHunk) {
            return -1;
        }
        return half === side ? area.cursorPosition : source.toSide(half, source.fromSide(side, area.cursorPosition));
    }

    function use(half: SplitSide, other: SplitSide): void {
        side = half.side;
        if (half.area.hasSelection || wholeLines) {
            other.area.deselect();
        }
    }

    function reveal(area: DiffArea): void {
        const place = area.cursorRectangle;
        if (wholeLines) {
            // The end of a line does not matter then.
        } else if (place.x < scrollX) {
            scrollTo(place.x - area.leftPadding);
        } else if (place.x + place.width > scrollX + shownWidth) {
            scrollTo(place.x + place.width - shownWidth);
        }
        revealRequested(area, place);
    }

    SplitSide {
        id: oldSide

        visible: !split.contentOnly
        width: visible ? Math.floor(parent.width / 2) : 0
        height: parent.height
        source: split.source
        side: 0
        seenFrom: split.seenFrom
        seenTo: split.seenTo
        scrollX: split.scrollX
        mark: split.markOf(0)
        wholeLines: split.wholeLines
        onUsed: split.use(oldSide, newSide)
        onMenuRequested: split.menuRequested()
        onReloadRequested: split.reloadRequested()
        onCursorMoved: split.reveal(area)
    }
    SplitSide {
        id: newSide

        x: split.contentOnly ? 0 : oldSide.width + separator.width
        y: -split.hiddenTop
        width: parent.width - x
        height: parent.height + split.hiddenTop
        source: split.source
        side: 1
        seenFrom: split.seenFrom + split.hiddenTop
        seenTo: split.seenTo + split.hiddenTop
        scrollX: split.scrollX
        mark: split.markOf(1)
        wholeLines: split.wholeLines
        onUsed: split.use(newSide, oldSide)
        onMenuRequested: split.menuRequested()
        onReloadRequested: split.reloadRequested()
        onCursorMoved: split.reveal(area)
    }
    Kirigami.Separator {
        id: separator

        visible: !split.contentOnly
        x: oldSide.width
        height: parent.height
    }

    WheelHandler {
        orientation: Qt.Horizontal
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        enabled: bar.visible
        onWheel: event => split.scrollTo(split.scrollX - (event.pixelDelta.x || event.angleDelta.x / 2))
    }
    WheelHandler {
        acceptedModifiers: Qt.ShiftModifier
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        enabled: bar.visible
        onWheel: event => split.scrollTo(split.scrollX - (event.pixelDelta.y || event.angleDelta.y / 2))
    }

    QQC2.ScrollBar {
        id: bar

        objectName: "splitScrollBar"
        // At the bottom of what can be seen, also of a long change
        y: split.seenTo - height
        width: parent.width
        orientation: Qt.Horizontal
        policy: QQC2.ScrollBar.AlwaysOn
        visible: split.textWidth > split.shownWidth + 1
        size: Math.min(1, split.shownWidth / Math.max(1, split.textWidth))
        onPositionChanged: {
            if (pressed) {
                split.scrollTo(position * split.textWidth);
            }
        }

        Binding on position {
            when: !bar.pressed
            value: split.scrollX / Math.max(1, split.textWidth)
        }
    }
}
