import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// The changes of several files, one below the other, each of which can be folded
Rectangle {
    id: view

    required property var model
    /// Only files with this in their path are shown.
    property string filter: ""
    /// How many files are left out
    required property int hiddenFiles
    /// Where the files are in the folder of the open repository, with a slash at the end; for those of a submodule
    property string folder: ""
    property bool hasHistory: true

    signal expandRequested(index: int, expand: bool)
    signal historyRequested(path: string)
    signal moreRequested

    function goToTop(): void {
        flickable.contentY = 0;
    }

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
                    model: view.model

                    delegate: CommitFile {
                        id: file

                        readonly property string wanted: view.filter.toLowerCase()

                        width: column.width
                        visible: path.toLowerCase().includes(wanted) || oldPath.toLowerCase().includes(wanted)
                        viewTop: flickable.contentY - y
                        viewHeight: flickable.height
                        folder: view.folder
                        hasHistory: view.hasHistory
                        onExpandRequested: expand => view.expandRequested(index, expand)
                        onHistoryRequested: path => view.historyRequested(path)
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
                    visible: view.hiddenFiles > 0
                    text: i18n("Show more files ({count})").replace("{count}", view.hiddenFiles)
                    onClicked: view.moreRequested()
                }
            }
        }
    }
}
