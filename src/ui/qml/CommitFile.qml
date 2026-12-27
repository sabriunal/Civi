import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// A file of a commit. It unfolds to show what was changed.
Column {
    id: file

    required property int index
    required property string path
    required property string oldPath
    required property string kind
    required property int added
    required property int removed
    required property bool isBinary
    required property bool expanded
    required property var source

    /// The part of this item that can be seen. The lines are only painted there, because a
    /// picture of a long change would be too large.
    property real viewTop: 0
    property real viewHeight: 0

    signal insertRequested(text: string)
    /// Asks to scroll to a part of `item`.
    signal revealRequested(item: Item, place: rect)

    function focusHeader(): void {
        header.forceActiveFocus();
    }

    QQC2.ItemDelegate {
        id: header

        objectName: "commitFile"
        width: parent.width
        leftPadding: Kirigami.Units.smallSpacing
        text: file.path
        Accessible.name: file.kind + " " + file.path
        Accessible.description: i18n("{added} lines added, {removed} removed").replace("{added}", file.added).replace("{removed}", file.removed)
        activeFocusOnTab: true
        onClicked: history.setFileExpanded(file.index, !file.expanded)
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()

        QQC2.ToolTip.text: file.oldPath ? file.kind + ": " + file.oldPath + " → " + file.path : file.kind
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: fileMenu.popup()
        }

        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing

            Kirigami.Icon {
                source: file.expanded ? "arrow-down" : "arrow-right"
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
            }
            QQC2.Label {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                horizontalAlignment: Text.AlignRight
                text: file.isBinary ? "" : file.added + file.removed
            }
            Rectangle {
                id: bar

                readonly property int total: file.added + file.removed

                implicitWidth: Kirigami.Units.gridUnit * 3
                implicitHeight: 5
                radius: height / 2
                opacity: total > 0 ? 1 : 0.4
                color: total > 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor

                Rectangle {
                    // Even a single line is to be seen.
                    width: file.added === 0 ? 0 : file.removed === 0 ? bar.width : Math.max(4, Math.min(bar.width - 4, bar.width * file.added / bar.total))
                    height: parent.height
                    radius: bar.radius
                    color: Kirigami.Theme.positiveTextColor
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                text: file.oldPath ? file.oldPath + " → " + file.path : file.path
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }
        }
    }

    QQC2.Menu {
        id: fileMenu

        QQC2.MenuItem {
            text: i18n("Copy Name")
            icon.name: "edit-copy"
            onTriggered: repository.copyText(file.path)
        }
        QQC2.MenuItem {
            text: i18n("Add Name to Message")
            icon.name: "insert-text"
            onTriggered: file.insertRequested(file.path)
        }
        QQC2.MenuItem {
            text: i18n("Show History of File")
            icon.name: "view-history"
            onTriggered: {
                history.searchField = 2;
                history.searchText = file.path;
            }
        }
    }

    Loader {
        id: loader

        width: parent.width
        active: file.expanded && file.source?.isLoaded === true
        visible: active
        sourceComponent: file.source?.hasHunks ? change : note
    }

    Component {
        id: note

        QQC2.Label {
            leftPadding: Kirigami.Units.gridUnit * 2
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Kirigami.Theme.disabledTextColor
            // Such as that a file is binary, or a new name
            text: file.source.diffError || file.source.diff.trim() || i18n("The content is empty or has not changed")
        }
    }

    Component {
        id: change

        Item {
            id: box

            readonly property real seenFrom: Math.max(0, Math.min(height, file.viewTop - loader.y))
            readonly property real seenTo: Math.max(seenFrom, Math.min(height, file.viewTop + file.viewHeight - loader.y))

            implicitHeight: area.implicitHeight

            DiffLines {
                y: box.seenFrom
                width: parent.width
                height: box.seenTo - box.seenFrom
                document: area.textDocument
                diff: area.text
                offset: gutter.offset
                addedColor: Kirigami.Theme.positiveBackgroundColor
                removedColor: Kirigami.Theme.negativeBackgroundColor
                headerColor: Kirigami.Theme.alternateBackgroundColor
                cursor: -1
            }
            DiffLines {
                id: gutter

                y: box.seenFrom
                width: 2 * (metrics.advanceWidth("9") * Math.max(2, digits) + 12)
                height: box.seenTo - box.seenFrom
                document: area.textDocument
                diff: area.text
                offset: area.topPadding - box.seenFrom
                numbers: true
                cursor: -1
                font: area.font
                color: Kirigami.Theme.disabledTextColor
            }
            FontMetrics {
                id: metrics
                font: area.font
            }
            DiffArea {
                id: area

                objectName: "diff"
                source: file.source
                x: gutter.width
                width: parent.width - x
                // Only the whole commit scrolls, so long lines are wrapped.
                wrapMode: TextEdit.Wrap
                Component.onCompleted: load()
                onReloadRequested: load()
                onMenuRequested: diffMenu.popup()
                onCursorRectangleChanged: {
                    if (activeFocus) {
                        file.revealRequested(area, cursorRectangle);
                    }
                }
            }

            Kirigami.Action {
                id: insertAction

                text: i18n("Add Selection to Message")
                icon.name: "insert-text"
                shortcut: "Ctrl+Shift+M"
                // Several changes may be unfolded; it is about the one with the focus.
                enabled: area.visible && area.activeFocus && area.hasSelection
                onTriggered: diffMenu.insert()
            }
            QQC2.Menu {
                id: diffMenu

                function insert(): void {
                    file.insertRequested(file.source.code(area.selectionStart, area.selectionEnd));
                }

                QQC2.MenuItem {
                    text: i18n("Copy")
                    icon.name: "edit-copy"
                    enabled: area.hasSelection
                    onTriggered: area.copyPart(false)
                }
                QQC2.MenuItem {
                    text: i18n("Copy with + and − Signs")
                    icon.name: "edit-copy"
                    enabled: area.hasSelection
                    onTriggered: area.copyPart(true)
                }
                QQC2.MenuItem {
                    text: i18n("Select All")
                    icon.name: "edit-select-all"
                    onTriggered: area.selectAll()
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    text: insertAction.text
                    icon.name: "insert-text"
                    enabled: area.hasSelection
                    onTriggered: diffMenu.insert()
                }
            }
        }
    }
}
