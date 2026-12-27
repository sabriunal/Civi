import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The other repositories that are in folders of this one, to open them and to get the commits
// that belong to this one
Kirigami.Dialog {
    id: dialog

    objectName: "submodulesDialog"
    title: i18n("Submodules")
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close
    customFooterActions: Kirigami.Action {
        text: i18n("Update All…")
        icon.name: "download"
        enabled: !remote.busy
        onTriggered: remote.updateSubmodules()
    }
    onAboutToShow: repository.loadSubmodules()

    Connections {
        target: repository
        enabled: dialog.visible
        function onRefreshed(): void {
            repository.loadSubmodules();
        }
        function onRepositoryChanged(): void {
            dialog.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Repeater {
            model: repository.submodules

            delegate: RowLayout {
                id: row

                required property var modelData

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    QQC2.Label {
                        objectName: "submoduleName"
                        Layout.fillWidth: true
                        text: row.modelData.path
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        font.bold: true
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.modelData.state
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                QQC2.ToolButton {
                    objectName: "openSubmodule"
                    text: i18n("Open")
                    icon.name: "folder-open"
                    enabled: row.modelData.isFetched
                    onClicked: repository.openPath(repository.folder + "/" + row.modelData.path)
                }
            }
        }
        QQC2.Label {
            Layout.fillWidth: true
            text: i18n("Updating brings all of them to the commits that belong to this repository.")
            wrapMode: Text.Wrap
        }
    }
}
