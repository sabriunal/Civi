import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.dateandtime as DateAndTime

// Chooses from which time the commits are.
RowLayout {
    id: filter

    required property var history

    spacing: Kirigami.Units.smallSpacing

    QQC2.ComboBox {
        objectName: "historyPeriod"
        // In the order of HistoryController::Period
        model: [i18n("Any time"), i18n("Last 7 days"), i18n("Last 30 days"), i18n("Last year"), i18n("From – to")]
        currentIndex: history.period
        onActivated: index => history.period = index
        Accessible.name: i18n("Date")
    }

    component DateButton: QQC2.Button {
        id: button

        required property date day
        required property string role

        signal picked(day: date)

        visible: history.period === 4
        text: day.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
        icon.name: "view-calendar"
        Accessible.name: role + " " + text
        onClicked: {
            calendar.createObject(filter, {
                button: button,
                value: day
            }).open();
        }

        QQC2.ToolTip.text: role
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    DateButton {
        objectName: "historySince"
        role: i18n("First day")
        day: history.since
        onPicked: day => history.setDays(day, history.until)
    }
    DateButton {
        objectName: "historyUntil"
        role: i18n("Last day")
        day: history.until
        onPicked: day => history.setDays(history.since, day)
    }

    // A new one each time: a calendar that is there already does not go to another date.
    Component {
        id: calendar

        DateAndTime.DatePopup {
            id: popup

            required property DateButton button

            objectName: "calendar"
            onClosed: destroy()

            parent: QQC2.Overlay.overlay
            anchors.centerIn: parent
            width: Kirigami.Units.gridUnit * 20
            height: Kirigami.Units.gridUnit * 20
            modal: true
            autoAccept: true
            onAccepted: {
                button.picked(value);
                close();
            }
        }
    }
}
