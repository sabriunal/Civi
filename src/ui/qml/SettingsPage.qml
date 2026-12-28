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

    header: QQC2.TabBar {
        id: tabs

        objectName: "settingsTabs"
        // From the top, when the other tab has its place
        onCurrentIndexChanged: Qt.callLater(() => page.flickable.contentY = page.flickable.originY - page.flickable.topMargin)

        QQC2.TabButton {
            text: i18n("General")
        }
        QQC2.TabButton {
            text: i18n("Changes")
        }
        QQC2.TabButton {
            text: i18n("Commits")
        }
        QQC2.TabButton {
            text: i18n("History")
        }
        // The first group is only in the menu; see ThemeAction.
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
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "watchSetting"
                text: i18n("Refresh when another program uses Git")
                description: i18n("After a commit or a change of branch in a terminal, for example")
                checked: repository.isWatched
                onToggled: repository.isWatched = checked
            }
        }

        FormCard.FormHeader {
            title: i18n("Date and Time")
        }
        FormCard.FormCard {
            FormCard.FormComboBoxDelegate {
                id: dates

                // Also after a format of one's own has become the same as one of the others
                property bool isCustom: false

                objectName: "dateSetting"
                text: i18n("Format")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: ["", "yyyy-MM-dd HH:mm", "dd.MM.yyyy HH:mm", "d MMM yyyy HH:mm", "d MMMM yyyy dddd HH:mm"].map(format => ({
                            text: format ? formatTime(new Date(), format) : i18n("As in the system: {example}").replace("{example}", () => formatTime(new Date(), "")),
                            value: format
                        })).concat({
                    text: i18n("Custom"),
                    value: "custom"
                })
                Component.onCompleted: {
                    const known = indexOfValue(dateFormat);
                    isCustom = known < 0;
                    currentIndex = isCustom ? count - 1 : known;
                }
                onActivated: {
                    isCustom = currentValue === "custom";
                    if (!isCustom) {
                        dateFormat = currentValue;
                    } else if (!dateFormat) {
                        dateFormat = "yyyy-MM-dd HH:mm";
                    }
                }
            }
            FormCard.FormTextFieldDelegate {
                objectName: "customDate"
                visible: dates.isCustom
                label: i18n("Custom format")
                description: i18n("dd: day, MM: month, yyyy: year, HH: hour, mm: minute")
                text: dateFormat
                statusMessage: formatTime(new Date(), dateFormat)
                onTextEdited: {
                    if (text.trim()) {
                        dateFormat = text;
                    }
                }
            }
        }
    }

    ColumnLayout {
        id: changes

        Layout.fillWidth: true
        spacing: 0
        visible: tabs.currentIndex === 1

        readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

        FormCard.FormCard {
            Layout.topMargin: Kirigami.Units.largeSpacing

            FormCard.FormComboBoxDelegate {
                objectName: "splitSetting"
                text: i18n("View")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                model: [i18n("Unified"), i18n("Split")]
                currentIndex: splitDiff ? 1 : 0
                onActivated: index => splitDiff = index === 1
            }
            FormCard.FormDelegateSeparator {}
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

        FormCard.FormHeader {
            title: i18n("Font")
        }
        FormCard.FormCard {
            FormCard.FormComboBoxDelegate {
                objectName: "fontSetting"
                text: i18n("For code and commit messages")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: codeFonts()
                Component.onCompleted: currentIndex = Math.max(0, indexOfValue(codeFontFamily))
                onActivated: codeFontFamily = currentValue
            }
            FormCard.FormSpinBoxDelegate {
                objectName: "fontSizeSetting"
                visible: codeFontFamily !== ""
                label: i18n("Size")
                from: 6
                to: 48
                value: codeFontSize
                onValueModified: codeFontSize = value
            }
        }

        FormCard.FormHeader {
            title: i18n("Colors of the Code")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                objectName: "highlightSetting"
                text: i18n("Color the code after its language")
                checked: highlightCode
                onToggled: highlightCode = checked
            }
            FormCard.FormComboBoxDelegate {
                objectName: "schemeSetting"

                readonly property string wanted: changes.dark ? darkCodeScheme : lightCodeScheme

                visible: highlightCode
                text: changes.dark ? i18n("Colors while the interface is dark") : i18n("Colors while the interface is light")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: codeSchemes(changes.dark)
                onModelChanged: Qt.callLater(show)
                Component.onCompleted: show()
                function show(): void {
                    currentIndex = Math.max(0, indexOfValue(wanted));
                }
                onActivated: {
                    if (changes.dark) {
                        darkCodeScheme = currentValue;
                    } else {
                        lightCodeScheme = currentValue;
                    }
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        visible: tabs.currentIndex === 2

        FormCard.FormCard {
            Layout.topMargin: Kirigami.Units.largeSpacing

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
            title: i18n("Commit Message")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                objectName: "subjectGuideSetting"
                text: i18n("Mark where the first line should end")
                description: i18n("A short vertical line in the first line")
                checked: showSubjectGuide
                onToggled: showSubjectGuide = checked
            }
            FormCard.FormSpinBoxDelegate {
                objectName: "subjectColumnSetting"
                visible: showSubjectGuide
                label: i18n("Column")
                from: 1
                to: 999
                value: subjectColumn
                onValueModified: subjectColumn = value
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "bodyGuideSetting"
                text: i18n("Mark where the other lines should end")
                description: i18n("A vertical line from top to bottom")
                checked: showBodyGuide
                onToggled: showBodyGuide = checked
            }
            FormCard.FormSpinBoxDelegate {
                objectName: "bodyColumnSetting"
                visible: showBodyGuide
                label: i18n("Column")
                from: 1
                to: 999
                value: bodyColumn
                onValueModified: bodyColumn = value
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "spellingSetting"
                text: i18n("Check spelling")
                checked: checkSpelling
                onToggled: checkSpelling = checked
            }
            FormCard.FormComboBoxDelegate {
                objectName: "spellingLanguageSetting"
                visible: checkSpelling
                text: i18n("Language of the messages")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                textRole: "text"
                valueRole: "value"
                model: dictionaries()
                Component.onCompleted: currentIndex = Math.max(0, indexOfValue(spellingLanguage))
                onActivated: spellingLanguage = currentValue
            }
        }

        FormCard.FormHeader {
            title: i18n("Previous Messages")
        }
        FormCard.FormCard {
            FormCard.FormSpinBoxDelegate {
                objectName: "pastMessagesSetting"
                label: i18n("Messages to keep at most")
                from: 1
                to: 100000
                stepSize: 10
                value: repository.maxPastMessages
                onValueModified: repository.maxPastMessages = value
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSpinBoxDelegate {
                objectName: "pastDaysSetting"
                label: i18n("Days to keep them at most")
                from: 1
                to: 36500
                stepSize: 30
                value: repository.maxPastDays
                onValueModified: repository.maxPastDays = value
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 0
        visible: tabs.currentIndex === 3

        FormCard.FormCard {
            Layout.topMargin: Kirigami.Units.largeSpacing

            FormCard.FormComboBoxDelegate {
                objectName: "selectionSetting"
                text: i18n("Default selection")
                description: i18n("Which commits are shown when a repository is opened")
                displayMode: FormCard.FormComboBoxDelegate.ComboBox
                // In the order of HistoryController::Selection
                model: [i18n("Current Branch"), i18n("All Branches"), i18n("All Commits")]
                Component.onCompleted: currentIndex = history.defaultSelection
                onActivated: index => history.defaultSelection = index
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "sideBySideSetting"
                text: i18n("Show the commit beside the list")
                description: i18n("In a wide window; otherwise it is below the list")
                checked: historySideBySide
                onToggled: historySideBySide = checked
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "avatarSetting"
                text: i18n("Show pictures of the authors")
                description: i18n("From gravatar.com, which gets a code made from each e-mail address")
                checked: showAvatars
                onToggled: showAvatars = checked
            }
        }

        FormCard.FormHeader {
            title: i18n("Columns")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                objectName: "headerSetting"
                text: i18n("Show the names of the columns")
                checked: history.showsHeader
                onToggled: history.showsHeader = checked
            }
            FormCard.FormDelegateSeparator {}
            Repeater {
                id: columns

                // Not the columns themselves, or the button that was clicked would go away
                model: history.columns.length

                delegate: FormCard.AbstractFormDelegate {
                    id: column

                    required property int index
                    readonly property string wanted: history.columns[index]
                    readonly property string name: wanted.replace("-", "")

                    objectName: "column-" + name
                    topPadding: 0
                    bottomPadding: 0
                    background: null
                    text: columnNames.of(name)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.CheckBox {
                            objectName: "showColumn-" + column.name
                            Layout.fillWidth: true
                            text: column.text
                            // The lines and the names of the branches are there.
                            enabled: column.name !== "subject"
                            checked: !column.wanted.startsWith("-")
                            onToggled: {
                                history.showColumn(column.name, checked);
                                checked = Qt.binding(() => !column.wanted.startsWith("-"));
                            }
                        }
                        QQC2.ToolButton {
                            objectName: "moveUp-" + column.name
                            icon.name: "arrow-up"
                            display: QQC2.AbstractButton.IconOnly
                            text: i18n("Move “{name}” to the left").replace("{name}", column.text)
                            enabled: column.index > 0
                            onClicked: history.moveColumn(column.name, -1)

                            QQC2.ToolTip.text: text
                            QQC2.ToolTip.visible: hovered
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        }
                        QQC2.ToolButton {
                            objectName: "moveDown-" + column.name
                            icon.name: "arrow-down"
                            display: QQC2.AbstractButton.IconOnly
                            text: i18n("Move “{name}” to the right").replace("{name}", column.text)
                            enabled: column.index < columns.count - 1
                            onClicked: history.moveColumn(column.name, 1)

                            QQC2.ToolTip.text: text
                            QQC2.ToolTip.visible: hovered
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        }
                    }
                }
            }
            ColumnNames {
                id: columnNames
            }
        }

        FormCard.FormHeader {
            title: i18n("Branches")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                objectName: "activitySetting"
                text: i18n("Sort by last activity")
                description: i18n("Otherwise by name")
                checked: history.sortsByActivity
                onToggled: history.sortsByActivity = checked
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "upstreamSetting"
                text: i18n("Show the remote branch with the local one")
                description: i18n("Also shows commits that have not been pulled yet")
                checked: history.showsUpstream
                onToggled: history.showsUpstream = checked
            }
        }

        FormCard.FormHeader {
            title: i18n("Commits")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                objectName: "collapseSetting"
                text: i18n("Collapse inactive lines")
                description: i18n("A line without commits ends with an arrow and comes back at its next commit")
                checked: history.collapsesLines
                onToggled: history.collapsesLines = checked
            }
            FormCard.FormSliderDelegate {
                objectName: "collapseAfterSetting"
                visible: history.collapsesLines
                label: i18n("Early or late")
                valueText: i18n("After {count} commits").replace("{count}", value)
                from: 5
                to: 55
                stepSize: 5
                value: history.collapseAfter
                onMoved: history.collapseAfter = value
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "mainlineSetting"
                text: i18n("Keep the current branch at the left")
                description: i18n("Its line goes straight down")
                checked: history.keepsMainline
                onToggled: history.keepsMainline = checked
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                objectName: "topologicalSetting"
                text: i18n("Keep the commits of a branch together")
                description: i18n("Topological order, otherwise by time")
                checked: history.isTopological
                onToggled: history.isTopological = checked
            }
        }
    }

    Repeater {
        model: colorThemes.slice(1)

        ColumnLayout {
            id: group

            required property int index
            required property var modelData

            Layout.fillWidth: true
            spacing: 0
            visible: tabs.currentIndex === index + 4

            FormCard.FormCard {
                Layout.topMargin: Kirigami.Units.largeSpacing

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
