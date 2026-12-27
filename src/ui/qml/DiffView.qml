import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The change of the selected file. It cannot be edited, but selected and copied.
ColumnLayout {
    id: view

    signal insertRequested(text: string)

    /// Whether parts can only be copied, but not staged or discarded
    property bool readOnly: false

    readonly property bool hasSelection: area.hasSelection

    property string shownPath
    property string shownOrigin

    spacing: 0

    function show(): void {
        // After staging a part, stay at the same place of the same file.
        const same = shownPath === repository.diffPath && shownOrigin === repository.diffOrigin;
        const position = same ? area.cursorPosition : 0;
        const y = same ? flickable.contentY : 0;
        shownPath = repository.diffPath;
        shownOrigin = repository.diffOrigin;
        area.load();
        area.cursorPosition = Math.min(position, area.length);
        flickable.contentX = 0;
        flickable.contentY = Math.max(0, Math.min(y, flickable.contentHeight - flickable.height));
    }

    function copy(withSigns: bool): void {
        area.copyPart(withSigns);
    }

    function hasHunk(position: int, step: int): bool {
        return repository.diff !== "" && repository.hunkFrom(position, step) >= 0;
    }

    function goToHunk(step: int): void {
        const position = repository.hunkFrom(area.cursorPosition, step);
        if (position >= 0) {
            area.cursorPosition = position;
            flickable.contentY = Math.max(0, Math.min(area.positionToRectangle(position).y - area.topPadding, flickable.contentHeight - flickable.height));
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
        displayHint: Kirigami.DisplayHint.IconOnly
        enabled: view.visible && view.hasHunk(area.cursorPosition, -1)
        onTriggered: view.goToHunk(-1)
    }
    Kirigami.Action {
        id: nextHunk

        text: i18n("Next Hunk")
        icon.name: "go-down-skip"
        shortcut: "Ctrl+Down"
        displayHint: Kirigami.DisplayHint.IconOnly
        enabled: view.visible && view.hasHunk(area.cursorPosition, 1)
        onTriggered: view.goToHunk(1)
    }
    Kirigami.Action {
        id: insertAction

        text: view.hasSelection ? i18n("Add Selection to Message") : i18n("Add Name to Message")
        icon.name: "insert-text"
        shortcut: "Ctrl+Shift+M"
        enabled: view.visible && repository.diffPath !== ""
        onTriggered: view.insertRequested(view.hasSelection ? repository.code(area.selectionStart, area.selectionEnd) : repository.diffPath)
    }
    Kirigami.Action {
        id: toggleAction

        text: {
            if (repository.diffIsStaged) {
                return view.hasSelection ? i18n("Unstage Selection") : i18n("Unstage Hunk");
            }
            return view.hasSelection ? i18n("Stage Selection") : i18n("Stage Hunk");
        }
        icon.name: repository.diffIsStaged ? "go-down" : "go-up"
        shortcut: "Ctrl+Shift+S"
        visible: !view.readOnly
        enabled: view.visible && visible && repository.hasHunks
        onTriggered: repository.toggleLines(area.selectionStart, area.selectionEnd)
    }
    Kirigami.Action {
        id: discardAction

        text: view.hasSelection ? i18n("Discard Selection…") : i18n("Discard Hunk…")
        icon.name: "edit-undo"
        visible: !view.readOnly && repository.canDiscardLines
        onTriggered: repository.discardLines(area.selectionStart, area.selectionEnd)
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        Layout.leftMargin: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing
        visible: repository.diffPath !== ""

        QQC2.Label {
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 6
            text: repository.diffPath
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        Kirigami.ActionToolBar {
            Layout.fillWidth: true
            Layout.preferredWidth: maximumContentWidth
            Layout.maximumWidth: maximumContentWidth
            alignment: Qt.AlignRight
            actions: [previousHunk, nextHunk, insertAction, toggleAction, discardAction]
        }
    }
    Kirigami.Separator {
        Layout.fillWidth: true
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        color: Kirigami.Theme.backgroundColor

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        DiffLines {
            anchors.fill: parent
            document: area.textDocument
            diff: area.text
            offset: gutter.offset
            addedColor: Kirigami.Theme.positiveBackgroundColor
            removedColor: Kirigami.Theme.negativeBackgroundColor
            headerColor: Kirigami.Theme.alternateBackgroundColor
            cursor: area.cursorPosition
            currentColor: Kirigami.Theme.highlightColor
        }
        DiffLines {
            id: gutter

            anchors {
                top: parent.top
                bottom: parent.bottom
                left: parent.left
            }
            visible: repository.hasHunks
            width: visible ? 2 * (metrics.advanceWidth("9") * Math.max(2, digits) + 12) : 0
            document: area.textDocument
            diff: area.text
            offset: area.topPadding - flickable.contentY
            numbers: true
            cursor: area.cursorPosition
            currentColor: Kirigami.Theme.highlightColor
            font: area.font
            color: Kirigami.Theme.disabledTextColor
        }
        FontMetrics {
            id: metrics
            font: area.font
        }

        QQC2.ScrollView {
            anchors {
                fill: parent
                leftMargin: gutter.width
            }

            Flickable {
                id: flickable

                contentWidth: Math.max(width, area.implicitWidth)
                contentHeight: Math.max(height, area.implicitHeight)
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
                    id: area

                    objectName: "diff"
                    source: repository
                    width: flickable.contentWidth
                    height: flickable.contentHeight
                    onReloadRequested: view.show()
                    onMenuRequested: menu.popup()

                    onCursorRectangleChanged: {
                        if (activeFocus) {
                            flickable.reveal(cursorRectangle);
                        }
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: area.length === 0
            text: {
                if (repository.diffError) {
                    return repository.diffError;
                }
                return repository.diffPath === "" ? i18n("There are no changes to be committed") : i18n("The content is empty or has not changed");
            }
        }
    }

    QQC2.Menu {
        id: menu

        objectName: view.readOnly ? "readOnlyDiffMenu" : "diffMenu"
        QQC2.MenuItem {
            text: i18n("Copy")
            icon.name: "edit-copy"
            enabled: view.hasSelection
            onTriggered: view.copy(false)
        }
        QQC2.MenuItem {
            text: i18n("Copy with + and − Signs")
            icon.name: "edit-copy"
            enabled: view.hasSelection
            onTriggered: view.copy(true)
        }
        QQC2.MenuItem {
            text: i18n("Select All")
            icon.name: "edit-select-all"
            onTriggered: area.selectAll()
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
