import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

// What can be done with a selection in the change of a commit
QQC2.Menu {
    id: menu

    required property DiffArea area
    property bool hasSigns: true

    signal insertRequested(text: string)

    readonly property Kirigami.Action insertAction: Kirigami.Action {
        text: i18n("Add Selection to Message")
        icon.name: "insert-text"
        shortcut: "Ctrl+Shift+M"
        // Several changes may be unfolded; it is about the one with the focus.
        enabled: menu.area.visible && menu.area.activeFocus && menu.area.hasSelection
        onTriggered: menu.insertRequested(menu.area.selectedCode())
    }

    QQC2.MenuItem {
        text: i18n("Copy")
        icon.name: "edit-copy"
        enabled: menu.area.hasSelection
        onTriggered: menu.area.copyPart(false)
    }
    QQC2.MenuItem {
        text: i18n("Copy with + and − Signs")
        visible: menu.hasSigns
        height: visible ? implicitHeight : 0
        icon.name: "edit-copy"
        enabled: menu.area.hasSelection
        onTriggered: menu.area.copyPart(true)
    }
    QQC2.MenuItem {
        text: i18n("Select All")
        icon.name: "edit-select-all"
        onTriggered: menu.area.selectAll()
    }
    QQC2.MenuSeparator {}
    QQC2.MenuItem {
        text: menu.insertAction.text
        icon.name: "insert-text"
        enabled: menu.area.hasSelection
        onTriggered: menu.insertRequested(menu.area.selectedCode())
    }
}
