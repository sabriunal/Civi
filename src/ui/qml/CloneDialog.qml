import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Kirigami.Dialog {
    id: dialog

    // In the sandbox, the home folder is not that of the user, and a repository there would be lost.
    property url parentFolder: isSandboxed ? "" : StandardPaths.writableLocation(StandardPaths.HomeLocation)
    readonly property bool canClone: address.text.trim() !== "" && parentFolder.toString() !== "" && !remote.busy

    function submit(): void {
        if (canClone) {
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
        enabled: dialog.canClone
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
            objectName: "cloneFolder"
            // xgettext takes two slashes for a comment, so nothing to translate can follow them.
            readonly property string path: decodeURIComponent(dialog.parentFolder.toString().replace(/^file:\/\//, ""))
            text: path ? shownPath(path) : i18n("Choose a Folder…")
            icon.name: "folder-open"
            onClicked: folderDialog.open()
        }
    }
}
