import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// A file of a commit, or of ChangesOverview. It unfolds to show what was changed.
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
    signal expandRequested(expand: bool)
    signal historyRequested(path: string)
    signal modeRequested(split: bool)
    /// Asks to scroll to a part of `item`.
    signal revealRequested(item: Item, place: rect)

    readonly property bool showsImages: file.source?.hasImages === true && (!file.source.hasHunks || imageButton.checked)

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
        onClicked: file.expandRequested(!file.expanded)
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
            QQC2.ToolButton {
                id: imageButton

                visible: file.expanded && file.source?.hasImages === true && file.source.hasHunks
                text: i18n("Picture")
                icon.name: "view-preview"
                checkable: true
            }
            DiffModeSwitch {
                visible: file.expanded && !file.showsImages && (file.source?.hasHunks === true || (ignoreWhitespace && file.added + file.removed > 0))
                hasLines: file.source?.hasHunks === true
                // The name of the file needs the room more.
                showsText: showActionText && file.width > Kirigami.Units.gridUnit * 36
                onChosen: split => file.modeRequested(split)
            }
        }
    }

    FileMenu {
        id: fileMenu

        path: file.path
        onInsertRequested: text => file.insertRequested(text)
        onHistoryRequested: path => file.historyRequested(path)
    }

    Loader {
        id: loader

        width: parent.width
        active: file.expanded && file.source?.isLoaded === true
        visible: active
        sourceComponent: file.showsImages ? pictures : !file.source?.hasHunks ? note : splitDiff ? splitChange : change
    }

    Component {
        id: pictures

        ImageDiff {
            source: file.source
            maximumHeight: Kirigami.Units.gridUnit * 18
        }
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
            text: file.source.diffError || file.source.diff.trim() || (ignoreWhitespace && file.added + file.removed > 0 ? i18n("Nothing but whitespace has changed") : "") || i18n("The content is empty or has not changed")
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

            // With other options
            Connections {
                target: file.source
                function onDiffChanged(): void {
                    area.load();
                }
            }
            DiffMenu {
                id: diffMenu

                area: area
                onInsertRequested: text => file.insertRequested(text)
            }
        }
    }

    Component {
        id: splitChange

        SplitDiff {
            id: split

            source: file.source
            viewTop: file.viewTop - loader.y
            viewHeight: file.viewHeight
            Component.onCompleted: load()
            onReloadRequested: load()
            onRevealRequested: (item, place) => file.revealRequested(item, place)
            onMenuRequested: splitMenu.popup()

            Connections {
                target: file.source
                function onDiffChanged(): void {
                    split.load();
                }
            }
            DiffMenu {
                id: splitMenu

                area: split.area
                onInsertRequested: text => file.insertRequested(text)
            }
        }
    }
}
