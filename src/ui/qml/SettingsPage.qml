import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCardPage {
    id: page

    readonly property var dialog: QQC2.ApplicationWindow.window

    objectName: "settingsPage"
    title: i18n("Settings")

    FormCard.FormHeader {
        title: i18n("Commits")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            objectName: "signOffSetting"
            text: i18n("Add Signed-off-by signature")
            description: i18n("A line with your name at the end of each message")
            checked: repository.signOff
            onToggled: repository.signOff = checked
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            text: i18n("Add signature")
            description: i18n("With the key from the configuration of Git")
            checked: repository.sign
            onToggled: repository.sign = checked
        }
    }

    Repeater {
        model: colorThemes

        ColumnLayout {
            id: group

            required property var modelData

            Layout.fillWidth: true
            spacing: 0

            FormCard.FormHeader {
                title: group.modelData.title
            }
            FormCard.FormCard {
                GridLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    columns: Math.max(1, Math.floor(width / (Kirigami.Units.gridUnit * 8)))
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.largeSpacing
                    uniformCellWidths: true

                    Repeater {
                        model: group.modelData.themes

                        ThemeCard {
                            required property var modelData

                            objectName: "theme-" + modelData.value
                            Layout.fillWidth: true
                            theme: modelData
                            checked: colorTheme === modelData.value
                            onClicked: colorTheme = modelData.value
                        }
                    }
                }
            }
        }
    }
}
