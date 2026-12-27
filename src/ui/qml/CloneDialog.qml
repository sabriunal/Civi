import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.Dialog {
    id: dialog

    property url parentFolder: StandardPaths.writableLocation(StandardPaths.HomeLocation)

    function submit(): void {
        if (address.text.trim() !== "") {
            remote.clone(address.text.trim(), parentFolder);
            close();
        }
    }

    objectName: "cloneDialog"
    title: i18n("Clone Repository")
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: i18n("Clone")
        icon.name: "download"
        enabled: address.text.trim() !== "" && !remote.busy
        onTriggered: dialog.submit()
    }
    onOpened: address.forceActiveFocus()

    FolderDialog {
        id: folderDialog

        title: i18n("Folder for the new repository")
        currentFolder: dialog.parentFolder
        onAccepted: dialog.parentFolder = selectedFolder
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            text: i18n("Address:")
        }
        QQC2.TextField {
            id: address

            objectName: "cloneAddress"
            Layout.fillWidth: true
            placeholderText: "https://…"
            Accessible.name: i18n("Address:")
            onAccepted: dialog.submit()
        }
        QQC2.Label {
            text: i18n("A folder for it is created in:")
        }
        QQC2.Button {
            Layout.fillWidth: true
            text: decodeURIComponent(dialog.parentFolder.toString().replace(/^file:\/\//, ""))
            icon.name: "folder-open"
            onClicked: folderDialog.open()
        }
    }
}
