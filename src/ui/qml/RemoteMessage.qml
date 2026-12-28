import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// What is being done over the network, and how far it is. It floats above the window, so that
// nothing moves when it comes and goes.
Kirigami.AbstractCard {
    objectName: "remoteMessage"
    visible: remote.busy

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                text: remote.text
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }
            QQC2.ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: 100
                value: remote.percent
                indeterminate: remote.percent < 0
            }
        }
        QQC2.ToolButton {
            objectName: "cancelRemote"
            text: i18n("Cancel")
            icon.name: "dialog-cancel"
            onClicked: remote.cancel()
        }
    }
}
