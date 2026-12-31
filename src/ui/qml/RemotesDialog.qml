import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The remote repositories, to add, change or remove them
Kirigami.Dialog {
    id: dialog

    signal addRequested
    signal changeRequested(name: string, url: string)

    objectName: "remotesDialog"
    title: i18n("Remote Repositories")
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close
    customFooterActions: Kirigami.Action {
        text: i18n("Add…")
        icon.name: "list-add"
        onTriggered: dialog.addRequested()
    }

    component RowButton: QQC2.ToolButton {
        display: QQC2.AbstractButton.IconOnly
        enabled: !remote.busy

        QQC2.ToolTip.text: text
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            visible: repository.remotes.length === 0
            text: i18n("There are no remote repositories yet.")
            wrapMode: Text.Wrap
        }
        Repeater {
            model: repository.remotes

            delegate: RowLayout {
                id: row

                required property var modelData

                spacing: Kirigami.Units.smallSpacing

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    QQC2.Label {
                        objectName: "remoteName"
                        Layout.fillWidth: true
                        text: row.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.bold: true
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.modelData.address
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                RowButton {
                    objectName: "changeRemote"
                    text: i18n("Change Address…")
                    icon.name: "document-edit"
                    onClicked: dialog.changeRequested(row.modelData.name, row.modelData.url)
                }
                RowButton {
                    objectName: "removeRemote"
                    text: i18n("Remove Remote…")
                    icon.name: "edit-delete"
                    onClicked: repository.removeRemote(row.modelData.name)
                }
            }
        }
    }
}
