import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates

Kirigami.ScrollablePage {
    id: page

    required property Kirigami.Action openAction
    required property Kirigami.Action cloneAction

    objectName: "welcomePage"
    title: i18n("Repositories")
    actions: [openAction, cloneAction]

    ListView {
        id: list

        objectName: "recentRepositories"
        model: recentRepositories
        Accessible.name: page.title

        delegate: Delegates.RoundedItemDelegate {
            id: row

            required property string modelData

            text: modelData.slice(modelData.lastIndexOf("/") + 1)
            icon.name: "folder-git"
            onClicked: repository.openPath(modelData)

            contentItem: Delegates.SubtitleContentItem {
                itemDelegate: row
                subtitle: row.modelData

                QQC2.ToolButton {
                    text: i18n("Remove from List")
                    icon.name: "edit-clear-history"
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: forgetRepository(row.modelData)

                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            icon.name: "folder-git"
            text: i18n("No repositories yet")
            explanation: i18n("Open a folder with a Git repository to begin.")
            helpfulAction: page.openAction
        }
    }
}
