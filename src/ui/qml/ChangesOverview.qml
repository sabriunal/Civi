import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The changes of all files of a group, such as the staged ones, one below the other. Parts of them are staged
// in DiffView, which shows the file that is selected in the list.
ColumnLayout {
    id: view

    signal insertRequested(text: string)
    signal historyRequested(path: string)
    signal commitRequested

    property bool canCommit: false
    /// Only files with this in their path are shown, as in the list.
    property string filter: ""

    readonly property int shown: repository.overview

    objectName: "changesOverview"
    spacing: 0
    onShownChanged: flickable.contentY = 0

    QQC2.Label {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        text: [i18n("All staged changes"), i18n("All unstaged changes"), i18n("All untracked files"), i18n("All changed submodules")][view.shown] ?? ""
        elide: Text.ElideRight
    }
    Kirigami.Separator {
        Layout.fillWidth: true
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        color: Kirigami.Theme.backgroundColor

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        QQC2.ScrollView {
            anchors.fill: parent
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

            Flickable {
                id: flickable

                contentWidth: width
                contentHeight: column.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                function scrollTo(y: real): void {
                    contentY = Math.max(0, Math.min(y, contentHeight - height));
                }
                function reveal(item: Item, place: rect): void {
                    const y = item.mapToItem(contentItem, 0, place.y).y;
                    if (y < contentY) {
                        contentY = y;
                    } else if (y + place.height > contentY + height) {
                        contentY = y + place.height - height;
                    }
                }

                Column {
                    id: column

                    width: flickable.width

                    Repeater {
                        model: repository.overviewFiles

                        delegate: CommitFile {
                            id: file

                            readonly property string wanted: view.filter.toLowerCase()

                            width: column.width
                            visible: path.toLowerCase().includes(wanted) || oldPath.toLowerCase().includes(wanted)
                            viewTop: flickable.contentY - y
                            viewHeight: flickable.height
                            onExpandRequested: expand => repository.setOverviewExpanded(index, expand)
                            onHistoryRequested: path => view.historyRequested(path)
                            onInsertRequested: text => view.insertRequested(text)
                            onModeRequested: split => {
                                // All changes get another height, but this one stays where it is.
                                const before = file.mapToItem(flickable, 0, 0).y;
                                splitDiff = split;
                                Qt.callLater(() => flickable.scrollTo(flickable.contentY + file.mapToItem(flickable, 0, 0).y - before));
                            }
                            onRevealRequested: (item, place) => flickable.reveal(item, place)
                        }
                    }
                    QQC2.Button {
                        visible: repository.overviewHidden > 0
                        text: i18n("Show more files ({count})").replace("{count}", repository.overviewHidden)
                        onClicked: repository.showMoreOverview()
                    }
                }
            }
        }
    }
    Kirigami.Separator {
        Layout.fillWidth: true
    }
    QQC2.Button {
        objectName: "openCommit"
        Layout.alignment: Qt.AlignRight
        Layout.margins: Kirigami.Units.smallSpacing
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
