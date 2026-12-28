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

    // Without the color themes, there is nothing to choose between.
    header: QQC2.TabBar {
        id: tabs

        objectName: "settingsTabs"
        visible: count > 1
        // From the top, when the other tab has its place
        onCurrentIndexChanged: Qt.callLater(() => page.flickable.contentY = page.flickable.originY - page.flickable.topMargin)

        QQC2.TabButton {
            text: i18n("General")
        }
        // The first group is short and stands with the general settings.
        Repeater {
            model: colorThemes.slice(1)

            QQC2.TabButton {
                required property var modelData

                text: modelData.title
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        visible: tabs.currentIndex === 0

        FormCard.FormCard {
            Layout.topMargin: Kirigami.Units.largeSpacing

            FormCard.FormComboBoxDelegate {
                objectName: "languageSetting"
                text: i18n("Language")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: languages
                Component.onCompleted: currentIndex = Math.max(0, indexOfValue(language))
                onActivated: language = currentValue
            }
            FormCard.FormButtonDelegate {
                objectName: "restartButton"
                visible: languageNeedsRestart
                text: i18n("Restart Now")
                description: i18n("The language changes when Civi starts again")
                icon.name: "system-reboot"
                onClicked: restart()
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormComboBoxDelegate {
                objectName: "startViewSetting"
                text: i18n("Default view")
                description: i18n("What is shown when a repository is opened")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                // In the order of Backend::StartView
                model: [i18n("The last one used"), i18n("Changes"), i18n("History"), i18n("Files")]
                Component.onCompleted: currentIndex = startView
                onActivated: index => startView = index
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "actionTextSetting"
                text: i18n("Show text beside the icons")
                description: i18n("For the buttons of the toolbars")
                checked: showActionText
                onToggled: showActionText = checked
            }
        }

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

        FormCard.FormHeader {
            title: i18n("Changes")
        }
        FormCard.FormCard {
            FormCard.FormComboBoxDelegate {
                objectName: "contextSetting"
                text: i18n("Lines around changes")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: [3, 10, 25, -1].map(lines => ({
                            text: lines < 0 ? i18n("Whole file") : lines.toString(),
                            value: lines
                        }))
                Component.onCompleted: currentIndex = indexOfValue(contextLines)
                onActivated: contextLines = currentValue
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormComboBoxDelegate {
                text: i18n("Tab width")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                model: [2, 4, 8]
                Component.onCompleted: currentIndex = model.indexOf(tabWidth)
                onActivated: tabWidth = currentValue
            }
        }
    }

    Repeater {
        model: colorThemes

        ColumnLayout {
            id: group

            required property int index
            required property var modelData

            Layout.fillWidth: true
            Layout.topMargin: index > 0 ? Kirigami.Units.largeSpacing : 0
            spacing: 0
            visible: tabs.currentIndex === index

            FormCard.FormHeader {
                visible: group.index === 0 // The others have it on their tab.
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

                            readonly property bool isMode: group.index === 0

                            objectName: (isMode ? "mode-" : "theme-") + modelData.value
                            Layout.fillWidth: true
                            theme: isMode ? {
                                text: modelData.text,
                                previews: modePreviews[modelData.value]
                            } : modelData
                            checked: (isMode ? colorMode : colorTheme) === modelData.value
                            onClicked: {
                                if (isMode) {
                                    colorMode = modelData.value;
                                } else {
                                    colorTheme = modelData.value;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
