import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates

// The branches, tags and stashes whose history can be shown. Each kind can be folded.
QQC2.ScrollView {
    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

    ListView {
        id: refs

        objectName: "refs"
        clip: true
        activeFocusOnTab: true
        Accessible.name: i18n("Branches and tags")

        currentIndex: -1
        function follow(): void {
            currentIndex = model.findIndex(ref => !ref.isHeader && ref.id === history.ref);
        }
        function load(): void {
            // A new model would start at the top.
            const y = contentY;
            model = history.refs;
            follow();
            forceLayout();
            contentY = Math.max(originY, Math.min(y, originY + contentHeight - height));
        }
        function step(by: int): void {
            let place = currentIndex + by;
            while (model[place]?.isHeader) {
                place += by;
            }
            if (place >= 0 && place < count) {
                history.ref = model[place].id;
            }
        }
        model: []
        Component.onCompleted: load()
        Connections {
            target: history
            function onRefsChanged(): void {
                refs.load();
            }
            function onRefChanged(): void {
                refs.follow();
            }
        }
        Keys.onUpPressed: step(-1)
        Keys.onDownPressed: step(1)

        delegate: Delegates.RoundedItemDelegate {
            id: entry

            required property var modelData

            objectName: modelData.isHeader ? "refs-" + modelData.kind : ""
            text: modelData.name
            icon.name: {
                if (modelData.isHeader) {
                    return modelData.expanded ? "arrow-down" : "arrow-right";
                }
                return ({
                        branch: "vcs-branch",
                        remote: "folder-remote-symbolic",
                        tag: "tag-symbolic",
                        stash: "vcs-stash"
                    })[modelData.kind] ?? "view-history";
            }
            font.bold: modelData.isHeader || modelData.isCurrent
            highlighted: ListView.isCurrentItem
            onClicked: {
                if (modelData.isHeader) {
                    // Later, because this item goes away with the old list.
                    const kind = modelData.kind;
                    Qt.callLater(() => history.toggleRefs(kind));
                } else {
                    refs.forceActiveFocus();
                    history.ref = modelData.id;
                }
            }

            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                Delegates.DefaultContentItem {
                    Layout.fillWidth: true
                    itemDelegate: entry
                }
                QQC2.Label {
                    visible: entry.modelData.isHeader
                    text: entry.modelData.count ?? ""
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            QQC2.ToolTip.text: modelData.isCurrent ? i18n("Current branch: {branch}").replace("{branch}", () => modelData.name) : modelData.name
            QQC2.ToolTip.visible: hovered && !modelData.isHeader
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
