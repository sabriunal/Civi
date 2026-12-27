import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A folder or a file in the tree of a commit. A file unfolds to show its content.
Column {
    id: entry

    required property int index
    required property string name
    required property string path
    required property int depth
    required property string kind
    required property bool expanded
    required property var source
    /// How many more there are in the folder; then this is not an entry, but shows them.
    required property int hiddenCount

    /// The part of this item that can be seen
    property real viewTop: 0
    property real viewHeight: 0

    signal insertRequested(text: string)
    signal revealRequested(item: Item, place: rect)

    readonly property bool canUnfold: kind !== "submodule" && hiddenCount === 0

    QQC2.ItemDelegate {
        id: header

        objectName: "treeFile"
        width: parent.width
        leftPadding: Kirigami.Units.smallSpacing + entry.depth * Kirigami.Units.gridUnit
        text: entry.hiddenCount > 0 ? i18n("Show more files ({count})").replace("{count}", entry.hiddenCount) : entry.name
        activeFocusOnTab: true
        onClicked: history.toggleTree(entry.index)
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        Keys.onRightPressed: {
            if (entry.canUnfold && !entry.expanded) {
                clicked();
            }
        }
        Keys.onLeftPressed: {
            if (entry.expanded) {
                clicked();
            }
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            enabled: entry.hiddenCount === 0
            onTapped: fileMenu.popup()
        }

        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing

            Kirigami.Icon {
                source: entry.expanded ? "arrow-down" : "arrow-right"
                opacity: entry.canUnfold ? 1 : 0
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
            }
            Kirigami.Icon {
                visible: entry.hiddenCount === 0
                source: ({
                        folder: "folder",
                        link: "emblem-symbolic-link",
                        submodule: "folder-git"
                    })[entry.kind] ?? "text-x-generic"
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: header.text
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }
        }
    }

    FileMenu {
        id: fileMenu

        path: entry.path
        onInsertRequested: text => entry.insertRequested(text)
    }

    Loader {
        id: loader

        width: parent.width
        active: entry.expanded && entry.source?.isLoaded === true
        visible: active
        sourceComponent: entry.source?.hasImages ? picture : entry.source?.hasHunks ? content : note
    }

    Component {
        id: picture

        ImageDiff {
            source: entry.source
            contentOnly: true
            maximumHeight: Kirigami.Units.gridUnit * 18
        }
    }

    Component {
        id: note

        QQC2.Label {
            leftPadding: header.leftPadding + Kirigami.Units.gridUnit * 2
            topPadding: Kirigami.Units.smallSpacing
            bottomPadding: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Kirigami.Theme.disabledTextColor
            text: entry.source.diffError || i18n("The file is empty")
        }
    }

    Component {
        id: content

        SplitDiff {
            id: text

            source: entry.source
            contentOnly: true
            viewTop: entry.viewTop - loader.y
            viewHeight: entry.viewHeight
            Component.onCompleted: load()
            onReloadRequested: load()
            onRevealRequested: (item, place) => entry.revealRequested(item, place)
            onMenuRequested: menu.popup()

            DiffMenu {
                id: menu

                area: text.area
                hasSigns: false
                onInsertRequested: text => entry.insertRequested(text)
            }
        }
    }
}
