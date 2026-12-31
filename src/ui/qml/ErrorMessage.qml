import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// What went wrong last; every window shows it. It floats above the window, so that nothing moves
// when it comes and goes.
QQC2.Control {
    objectName: "errorMessage"
    visible: repository.error !== ""
    z: 1000
    width: Math.min(Kirigami.Units.gridUnit * 40, parent.width - Kirigami.Units.largeSpacing * 2)
    padding: Kirigami.Units.largeSpacing
    Accessible.role: Accessible.AlertMessage
    Accessible.name: repository.error

    background: Rectangle {
        radius: Kirigami.Units.cornerRadius
        color: Kirigami.Theme.negativeBackgroundColor
        border.color: Kirigami.Theme.negativeTextColor
    }
    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.Icon {
            Layout.alignment: Qt.AlignTop
            implicitWidth: Kirigami.Units.iconSizes.smallMedium
            implicitHeight: Kirigami.Units.iconSizes.smallMedium
            source: "dialog-error"
        }
        // What a hook writes may be long.
        QQC2.ScrollView {
            id: scroll

            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(label.implicitHeight, Kirigami.Units.gridUnit * 10)
            contentWidth: availableWidth

            Kirigami.SelectableLabel {
                id: label

                width: scroll.availableWidth
                text: repository.error
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
            }
        }
        QQC2.ToolButton {
            objectName: "closeError"
            Layout.alignment: Qt.AlignTop
            text: i18n("Close")
            icon.name: "dialog-close"
            display: QQC2.AbstractButton.IconOnly
            onClicked: repository.clearError()

            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
