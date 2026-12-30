import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The change of the selected file. It cannot be edited, but selected and copied.
ColumnLayout {
    id: view

    signal insertRequested(text: string)
    signal commitRequested

    /// Whether parts can only be copied, but not staged or discarded
    property bool readOnly: false
    /// For the button to commit, which is not there if this is read-only
    property bool canCommit: false

    /// Whether a picture is shown. A drawing can be shown as text, too.
    readonly property bool showsImages: repository.hasImages && (!repository.hasHunks || imageButton.checked)
    readonly property bool split: splitDiff && repository.hasHunks
    /// The text that is used, and its side; see DiffArea
    readonly property DiffArea area: split ? sides.area : unified
    readonly property int side: split ? sides.side : -1
    /// The cursor, as a position in the whole diff
    readonly property int position: split ? repository.fromSide(side, area.cursorPosition) : unified.cursorPosition
    readonly property Flickable scroller: split ? splitFlickable : flickable

    readonly property bool hasSelection: area.hasSelection

    readonly property bool showsText: showActionText && width > Kirigami.Units.gridUnit * 24
    // Without room, a button loses its text before it goes to another menu.
    readonly property int actionHint: Kirigami.DisplayHint.KeepVisible | (showsText ? 0 : Kirigami.DisplayHint.IconOnly)

    property string shownPath
    property string shownOrigin

    spacing: 0

    function show(): void {
        // After staging a part, stay at the same place of the same file.
        const same = shownPath === repository.diffPath && shownOrigin === repository.diffOrigin;
        const position = same ? area.cursorPosition : 0;
        const y = same ? scroller.contentY : 0;
        shownPath = repository.diffPath;
        shownOrigin = repository.diffOrigin;
        load();
        area.cursorPosition = Math.min(position, area.length);
        flickable.contentX = 0;
        scrollTo(y);
    }

    function load(): void {
        if (split) {
            sides.load();
        } else {
            unified.load();
        }
    }

    // The other view starts at the same hunk.
    onSplitChanged: {
        const position = split ? unified.cursorPosition : repository.fromSide(sides.side, sides.area.cursorPosition);
        load();
        goTo(Math.min(position, repository.diff.length));
    }

    function scrollTo(y: real): void {
        scroller.contentY = Math.max(0, Math.min(y, scroller.contentHeight - scroller.height));
    }

    function goTo(position: int): void {
        area.cursorPosition = split ? repository.toSide(side, position) : position;
        scrollTo(area.positionToRectangle(area.cursorPosition).y - area.topPadding);
    }

    readonly property string selectionHint: hasSelection ? i18n("The selected lines") : i18n("The marked hunk, or the lines that you select")

    function hasHunk(position: int, step: int): bool {
        return repository.diff !== "" && repository.hunkFrom(position, step) >= 0;
    }

    function goToHunk(step: int): void {
        const position = repository.hunkFrom(view.position, step);
        if (position >= 0) {
            goTo(position);
        }
    }

    Component.onCompleted: show()
    Connections {
        target: repository
        function onDiffChanged(): void {
            view.show();
        }
    }

    Kirigami.Action {
        id: previousHunk

        text: i18n("Previous Hunk")
        icon.name: "go-up-skip"
        shortcut: "Ctrl+Up"
        displayHint: buttons.navigationHint
        enabled: view.visible && view.hasHunk(view.position, -1)
        onTriggered: view.goToHunk(-1)
    }
    Kirigami.Action {
        id: nextHunk

        text: i18n("Next Hunk")
        icon.name: "go-down-skip"
        shortcut: "Ctrl+Down"
        displayHint: buttons.navigationHint
        enabled: view.visible && view.hasHunk(view.position, 1)
        onTriggered: view.goToHunk(1)
    }
    Kirigami.Action {
        id: insertAction

        text: i18n("Add Selection to Message")
        icon.name: "insert-text"
        displayHint: view.actionHint
        shortcut: "Ctrl+Shift+M"
        visible: view.hasSelection
        enabled: view.visible && view.hasSelection
        onTriggered: view.insertRequested(view.area.selectedCode())
    }
    Kirigami.Action {
        id: toggleAction

        // The words are those of gitg, also for the marked hunk, which it is about without a selection.
        text: repository.diffIsStaged ? i18n("Unstage Selection") : i18n("Stage Selection")
        icon.name: repository.diffIsStaged ? "value-decrease" : "value-increase"
        displayHint: view.actionHint
        shortcut: "Ctrl+Shift+S"
        visible: !view.readOnly
        enabled: view.visible && visible && repository.canChangeLines && !view.showsImages
        tooltip: repository.hasHunks && !repository.canChangeLines ? i18n("Not possible while whitespace is ignored") : view.selectionHint
        onTriggered: repository.toggleLines(view.area.selectionStart, view.area.selectionEnd, view.side)
    }
    Kirigami.Action {
        id: discardAction

        text: i18n("Discard Selection…")
        icon.name: "edit-undo"
        displayHint: view.actionHint
        visible: !view.readOnly && repository.canDiscardLines && !view.showsImages
        tooltip: view.selectionHint
        onTriggered: repository.discardLines(view.area.selectionStart, view.area.selectionEnd, view.side)
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        Layout.leftMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing
        visible: repository.diffPath !== ""

        QQC2.Label {
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 2
            text: repository.diffPath
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        QQC2.ToolButton {
            id: imageButton

            objectName: "showImages"
            visible: repository.hasImages && repository.hasHunks
            text: i18n("Picture")
            icon.name: "view-preview"
            checkable: true
        }
        DiffModeSwitch {
            // Without it, one could not turn off what hides all lines.
            visible: !view.showsImages && (repository.hasHunks || ignoreWhitespace)
            hasLines: repository.hasHunks
            showsText: view.showsText
            onChosen: split => splitDiff = split
        }
    }
    Kirigami.Separator {
        Layout.fillWidth: true
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        visible: !view.showsImages
        color: Kirigami.Theme.backgroundColor

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        DiffLines {
            anchors.fill: parent
            visible: !view.split
            document: unified.textDocument
            diff: unified.text
            offset: gutter.offset
            addedColor: Kirigami.Theme.positiveBackgroundColor
            removedColor: Kirigami.Theme.negativeBackgroundColor
            headerColor: Kirigami.Theme.alternateBackgroundColor
            cursor: unified.cursorPosition
            currentColor: Kirigami.Theme.highlightColor
        }
        DiffLines {
            id: gutter

            anchors {
                top: parent.top
                bottom: parent.bottom
                left: parent.left
            }
            visible: repository.hasHunks && !view.split
            width: visible ? 2 * (metrics.advanceWidth("9") * Math.max(2, digits) + 12) : 0
            document: unified.textDocument
            diff: unified.text
            offset: unified.topPadding - flickable.contentY
            numbers: true
            cursor: unified.cursorPosition
            currentColor: Kirigami.Theme.highlightColor
            font: unified.font
            color: Kirigami.Theme.disabledTextColor
        }
        FontMetrics {
            id: metrics
            font: unified.font
        }

        QQC2.ScrollView {
            visible: !view.split
            anchors {
                fill: parent
                leftMargin: gutter.width
            }

            Flickable {
                id: flickable

                contentWidth: Math.max(width, unified.implicitWidth)
                contentHeight: Math.max(height, unified.implicitHeight)
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                function reveal(place: rect): void {
                    if (place.x < contentX) {
                        contentX = place.x;
                    } else if (place.x + place.width > contentX + width) {
                        contentX = place.x + place.width - width;
                    }
                    if (place.y < contentY) {
                        contentY = place.y;
                    } else if (place.y + place.height > contentY + height) {
                        contentY = place.y + place.height - height;
                    }
                }

                DiffArea {
                    id: unified

                    objectName: "diff"
                    source: repository
                    width: flickable.contentWidth
                    height: flickable.contentHeight
                    onReloadRequested: {
                        if (!view.split) {
                            view.show();
                        }
                    }
                    onMenuRequested: menu.popup()

                    onCursorRectangleChanged: {
                        if (activeFocus) {
                            flickable.reveal(cursorRectangle);
                        }
                    }
                }
            }
        }

        QQC2.ScrollView {
            anchors.fill: parent
            visible: view.split
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

            Flickable {
                id: splitFlickable

                contentWidth: width
                contentHeight: Math.max(height, sides.implicitHeight)
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                SplitDiff {
                    id: sides

                    source: repository
                    width: splitFlickable.contentWidth
                    height: splitFlickable.contentHeight
                    viewTop: splitFlickable.contentY
                    viewHeight: splitFlickable.height
                    marksHunk: true
                    onReloadRequested: {
                        if (view.split) {
                            view.show();
                        }
                    }
                    onMenuRequested: menu.popup()
                    onRevealRequested: (item, place) => {
                        if (place.y < splitFlickable.contentY) {
                            view.scrollTo(place.y);
                        } else if (place.y + place.height > splitFlickable.contentY + splitFlickable.height) {
                            view.scrollTo(place.y + place.height - splitFlickable.height);
                        }
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            objectName: "noDiff"
            // Not while the files, or the change of the first one, are still being read
            visible: repository.diff === "" && repository.isRead && (repository.diffPath !== "" || repository.currentIndex < 0)
            text: {
                if (repository.diffError) {
                    return repository.diffError;
                }
                if (repository.diffPath !== "" && ignoreWhitespace) {
                    return i18n("Nothing but whitespace has changed");
                }
                return repository.diffPath === "" ? i18n("There are no changes to be committed") : i18n("The content is empty or has not changed");
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: view.showsImages
        color: Kirigami.Theme.backgroundColor

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        ImageDiff {
            objectName: "imageDiff"
            anchors.fill: parent
            anchors.margins: Kirigami.Units.largeSpacing
            source: repository
        }
    }

    // What can be done with the hunk or the selection is below the change, as in gitg.
    Kirigami.Separator {
        Layout.fillWidth: true
        visible: buttons.visible
    }
    RowLayout {
        id: buttons

        // Without room, those to go to another hunk lose their text first, both of them.
        readonly property real iconsWidth: Kirigami.Units.gridUnit * 5
        readonly property real commitWidth: view.readOnly ? 0 : commitButton.implicitWidth + spacing
        readonly property bool hasRoom: view.width - changes.maximumContentWidth - commitWidth > previousText.advanceWidth + nextText.advanceWidth + Kirigami.Units.gridUnit * 6
        readonly property int navigationHint: Kirigami.DisplayHint.KeepVisible | (view.showsText && hasRoom ? 0 : Kirigami.DisplayHint.IconOnly)

        objectName: "diffButtons"
        // One can also change the last commit when nothing has changed.
        visible: repository.diffPath !== "" || !view.readOnly
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        spacing: Kirigami.Units.smallSpacing

        TextMetrics {
            id: previousText
            text: previousHunk.text
        }
        TextMetrics {
            id: nextText
            text: nextHunk.text
        }
        Kirigami.ActionToolBar {
            Layout.minimumWidth: buttons.iconsWidth
            alignment: Qt.AlignLeft
            actions: [previousHunk, nextHunk]
        }
        Kirigami.ActionToolBar {
            id: changes

            Layout.fillWidth: false
            Layout.preferredWidth: Math.min(maximumContentWidth, view.width - buttons.iconsWidth - buttons.commitWidth - 3 * Kirigami.Units.smallSpacing)
            alignment: Qt.AlignRight
            flat: false
            // The one used most stays where it is, whatever the others are.
            actions: [insertAction, discardAction, toggleAction]
        }
        QQC2.Button {
            id: commitButton

            objectName: "openCommit"
            visible: !view.readOnly
            text: i18n("Commit…")
            icon.name: "vcs-commit"
            display: showActionText ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
            highlighted: enabled
            enabled: view.canCommit
            onClicked: view.commitRequested()

            QQC2.ToolTip.text: (showActionText ? "" : text + " – ") + shortcutText("Ctrl+Return")
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }

    QQC2.Menu {
        id: menu

        objectName: view.readOnly ? "readOnlyDiffMenu" : "diffMenu"
        QQC2.MenuItem {
            text: i18n("Copy")
            icon.name: "edit-copy"
            enabled: view.hasSelection
            onTriggered: view.area.copyPart(false)
        }
        QQC2.MenuItem {
            text: i18n("Copy with + and − Signs")
            icon.name: "edit-copy"
            enabled: view.hasSelection
            onTriggered: view.area.copyPart(true)
        }
        QQC2.MenuItem {
            text: i18n("Select All")
            icon.name: "edit-select-all"
            onTriggered: view.area.selectAll()
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            action: insertAction
        }
        QQC2.MenuItem {
            action: toggleAction
            visible: !view.readOnly
        }
        QQC2.MenuItem {
            action: discardAction
            visible: !view.readOnly
            enabled: repository.canDiscardLines
        }
    }
}
