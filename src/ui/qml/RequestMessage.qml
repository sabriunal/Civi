import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// After pushing, if the server has said where to make a pull request. It stays until it is used or closed.
Kirigami.AbstractCard {
    objectName: "requestMessage"
    visible: remote.requestAddress !== "" && !remote.busy

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            text: remote.pushedText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
        }
        QQC2.Button {
            objectName: "openRequest"
            text: remote.requestIsNew ? i18n("Create Pull Request") : i18n("Show Pull Request")
            icon.name: "internet-services"
            onClicked: remote.openRequest()

            // Where it leads, because the server has chosen that
            QQC2.ToolTip.text: remote.requestAddress
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        QQC2.ToolButton {
            objectName: "closeRequest"
            text: i18n("Close")
            icon.name: "dialog-close"
            display: QQC2.AbstractButton.IconOnly
            onClicked: remote.dismissRequest()

            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
