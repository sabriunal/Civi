import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.delegates as Delegates

// The messages of earlier commits, to use one again
QQC2.Popup {
    id: popup

    signal chosen(index: int)

    // Reading it from the repository copies all of them each time.
    readonly property var messages: repository.pastMessages
    readonly property string wanted: search.text.toLowerCase()

    padding: Kirigami.Units.smallSpacing
    focus: true
    onAboutToShow: {
        search.clear();
        search.forceActiveFocus();
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Kirigami.SearchField {
            id: search

            Layout.fillWidth: true
            Keys.onDownPressed: list.forceActiveFocus()
        }
        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

            ListView {
                id: list

                objectName: "pastMessages"
                // The places in the whole list, because that is what is chosen
                model: popup.messages.map((message, index) => index)
                    .filter(index => popup.messages[index].text.toLowerCase().includes(popup.wanted))
                clip: true
                Accessible.name: i18n("Previous commit messages")

                delegate: Delegates.RoundedItemDelegate {
                    id: row

                    required property int modelData
                    // Gone for a moment while the list is loaded again
                    readonly property var message: popup.messages[modelData] ?? {text: "", subject: "", time: new Date()}

                    text: message.subject
                    onClicked: {
                        popup.chosen(modelData);
                        popup.close();
                    }
                    Keys.onReturnPressed: clicked()
                    Keys.onEnterPressed: clicked()

                    contentItem: Delegates.SubtitleContentItem {
                        itemDelegate: row
                        subtitle: formatTime(row.message.time, dateFormat)
                    }

                    QQC2.ToolTip.text: message.text
                    QQC2.ToolTip.visible: hovered && message.text !== message.subject
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }

                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    visible: list.count === 0
                    text: i18n("No messages found")
                }
            }
        }
    }
}
