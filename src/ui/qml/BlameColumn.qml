import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// Who changed the lines of the file last, beside them. Only what can be seen is there, because a
// file may have thousands of lines, each from another commit.
Item {
    id: column

    /// The FileBrowser that shows the file
    required property var browser
    /// The height of one line of the text, whose first line is at the top of this
    required property real lineHeight
    required property real seenFrom
    required property real seenTo

    signal commitRequested(hash: string)
    /// The file as it was after a commit, maybe under another name
    signal fileRequested(hash: string, path: string)

    readonly property int firstBlock: column.browser.blameCount > 0 ? column.browser.blameAt(Math.floor(seenFrom / lineHeight)) : 0
    readonly property int lastBlock: column.browser.blameCount > 0 ? column.browser.blameAt(Math.floor(seenTo / lineHeight)) : -1

    clip: true

    Repeater {
        model: column.lastBlock - column.firstBlock + 1

        delegate: QQC2.ItemDelegate {
            id: block

            required property int index
            readonly property var lines: column.browser.blameBlock(column.firstBlock + index)

            objectName: "blameBlock"
            y: (lines.first ?? 0) * column.lineHeight
            width: column.width
            height: (lines.count ?? 0) * column.lineHeight
            padding: 0
            topInset: 0
            bottomInset: 0
            leftInset: 0
            rightInset: 0
            Accessible.name: (lines.author ?? "") + ", " + (lines.subject ?? "")
            onClicked: {
                menu.lines = lines;
                menu.popup();
            }

            QQC2.ToolTip.visible: hovered && !menu.visible
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            QQC2.ToolTip.text: (lines.subject ?? "") + "\n" + (lines.author ?? "") + " <" + (lines.email ?? "") + ">\n"
                + (lines.time ? formatTime(lines.time, dateFormat) : "") + "  " + (lines.hash ?? "").slice(0, 10)

            contentItem: Item {
                // The newer the change, the stronger the color
                Rectangle {
                    width: 3
                    height: parent.height
                    color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.15 + 0.85 * (block.lines.age ?? 0))
                }
                Rectangle {
                    width: parent.width
                    height: 1
                    visible: (block.lines.first ?? 0) > 0
                    color: Kirigami.Theme.alternateBackgroundColor
                }
                Item {
                    x: Kirigami.Units.largeSpacing
                    // Of a long part, it stays in view.
                    y: Math.max(0, Math.min(column.seenFrom - block.y, block.height - height))
                    width: parent.width - 2 * x
                    height: column.lineHeight * (subject.visible ? 2 : 1)

                    QQC2.Label {
                        width: parent.width - time.width - Kirigami.Units.smallSpacing
                        height: column.lineHeight
                        verticalAlignment: Text.AlignVCenter
                        text: block.lines.author ?? ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        id: time

                        anchors.right: parent.right
                        height: column.lineHeight
                        verticalAlignment: Text.AlignVCenter
                        text: block.lines.time ? formatDay(block.lines.time, dateFormat) : ""
                        color: Kirigami.Theme.disabledTextColor
                    }
                    QQC2.Label {
                        id: subject

                        y: column.lineHeight
                        width: parent.width
                        height: column.lineHeight
                        verticalAlignment: Text.AlignVCenter
                        visible: (block.lines.count ?? 0) > 1
                        text: block.lines.subject ?? ""
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }

    QQC2.Menu {
        id: menu

        property var lines: ({})

        objectName: "blameMenu"

        QQC2.MenuItem {
            objectName: "blameCommit"
            text: i18n("Show Commit")
            icon.name: "vcs-commit"
            onTriggered: column.commitRequested(menu.lines.hash)
        }
        QQC2.MenuItem {
            objectName: "blameBefore"
            text: i18n("File Before This Change")
            icon.name: "go-previous"
            // The commit that added the file has nothing before it.
            enabled: (menu.lines.previousHash ?? "") !== ""
            onTriggered: column.fileRequested(menu.lines.previousHash, menu.lines.previousPath)
        }
        QQC2.MenuItem {
            text: i18n("Copy Hash")
            icon.name: "edit-copy"
            onTriggered: repository.copyText(menu.lines.hash)
        }
    }

    // It can take a while, and the place is there from the start.
    QQC2.BusyIndicator {
        y: column.seenFrom + Kirigami.Units.largeSpacing
        anchors.horizontalCenter: parent.horizontalCenter
        visible: column.browser.blameCount === 0 && column.browser.blameError === ""
    }
    QQC2.Label {
        y: column.seenFrom
        width: parent.width
        padding: Kirigami.Units.largeSpacing
        visible: column.browser.blameError !== ""
        text: column.browser.blameError
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }
}
