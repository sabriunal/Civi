import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// What is being done over the network, and how far it is
QQC2.Control {
    objectName: "remoteMessage"
    visible: remote.busy
    padding: Kirigami.Units.smallSpacing
    leftPadding: Kirigami.Units.largeSpacing

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            text: remote.text
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
        }
        QQC2.ProgressBar {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 10
            from: 0
            to: 100
            value: remote.percent
            indeterminate: remote.percent < 0
        }
        QQC2.ToolButton {
            objectName: "cancelRemote"
            text: i18n("Cancel")
            icon.name: "dialog-cancel"
            onClicked: remote.cancel()
        }
    }
}
