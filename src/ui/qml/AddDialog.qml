import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Asks which repositories of a folder to add. The dialog of the desktop only lets one choose a single folder.
Kirigami.Dialog {
    id: dialog

    property list<string> found
    property list<string> chosen

    readonly property list<string> known: recentRepositories.map(folder => shownPath(folder))
    readonly property list<string> fresh: found.filter(folder => !known.includes(shownPath(folder)))

    function ask(folders: list<string>): void {
        found = folders;
        chosen = fresh;
        open();
    }

    objectName: "addSeveralDialog"
    title: i18n("Add Repositories")
    preferredWidth: Kirigami.Units.gridUnit * 28
    maximumHeight: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        objectName: "addChosen"
        text: i18n("Add")
        icon.name: "list-add"
        enabled: dialog.chosen.length > 0
        onTriggered: {
            addRepositories(dialog.chosen);
            dialog.close();
        }
    }

    ColumnLayout {
        spacing: 0

        QQC2.CheckBox {
            objectName: "chooseAll"
            Layout.fillWidth: true
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            text: i18n("Select All")
            font.bold: true
            enabled: dialog.fresh.length > 0
            checked: enabled && dialog.chosen.length === dialog.fresh.length
            onToggled: dialog.chosen = checked ? dialog.fresh : []
        }
        Repeater {
            model: dialog.found

            delegate: QQC2.CheckBox {
                required property string modelData
                readonly property bool isKnown: !dialog.fresh.includes(modelData)

                objectName: "foundRepository"
                Layout.fillWidth: true
                text: isKnown ? i18n("{name} (already in the list)").replace("{name}", () => name) : name
                readonly property string name: modelData.slice(modelData.lastIndexOf("/") + 1)
                enabled: !isKnown
                checked: isKnown || dialog.chosen.includes(modelData)
                onToggled: dialog.chosen = dialog.found.filter(folder => folder === modelData ? checked : dialog.chosen.includes(folder))

                QQC2.ToolTip.text: shownPath(modelData)
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }
    }
}
