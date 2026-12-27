import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The old and the new picture: beside each other, or on top of each other with a slider
ColumnLayout {
    id: images

    /// A DiffSource
    required property var source
    /// Shows only the new one, without a title. This is for a file that has not changed.
    property bool contentOnly: false
    /// So that a large picture does not fill the page of a commit
    property real maximumHeight: Infinity

    readonly property bool hasBoth: source.oldImageSize.width > 0 && source.newImageSize.width > 0
    readonly property size frame: {
        const before = contentOnly ? Qt.size(0, 0) : source.oldImageSize;
        return Qt.size(Math.max(before.width, source.newImageSize.width), Math.max(before.height, source.newImageSize.height));
    }
    property bool overlaid: false

    spacing: Kirigami.Units.smallSpacing

    component Title: QQC2.Label {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }
    component Picture: ImageView {
        frame: images.frame
        implicitWidth: images.frame.width
        implicitHeight: Math.min(images.frame.height, images.maximumHeight)
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        Layout.minimumHeight: 0
        Layout.preferredWidth: 1 // the same for both
    }
    component Side: ColumnLayout {
        id: side

        required property string title
        required property string info
        required property var picture

        visible: info !== ""
        spacing: Kirigami.Units.smallSpacing

        Title {
            visible: !images.contentOnly
            text: side.title
            font.bold: true
        }
        Picture {
            image: side.picture
            Accessible.role: Accessible.Graphic
            Accessible.name: side.title + ", " + side.info
        }
        Title {
            text: side.info
            color: Kirigami.Theme.disabledTextColor
        }
    }

    RowLayout {
        Layout.alignment: Qt.AlignHCenter
        visible: images.hasBoth && !images.contentOnly
        spacing: 0

        QQC2.Button {
            objectName: "imagesBeside"
            text: i18n("Side by Side")
            checkable: true
            checked: !images.overlaid
            focusPolicy: Qt.TabFocus
            onClicked: {
                images.overlaid = false;
                checked = Qt.binding(() => !images.overlaid);
            }
        }
        QQC2.Button {
            objectName: "imagesOverlaid"
            text: i18n("Overlaid")
            checkable: true
            checked: images.overlaid
            focusPolicy: Qt.TabFocus
            onClicked: {
                images.overlaid = true;
                checked = Qt.binding(() => images.overlaid);
            }
        }
    }

    RowLayout {
        visible: !images.overlaid || !images.hasBoth
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Kirigami.Units.largeSpacing
        uniformCellSizes: true

        Side {
            objectName: "oldImage"
            visible: info !== "" && !images.contentOnly
            title: images.source.oldImageTitle
            info: images.source.oldImageInfo
            picture: images.source.oldImage
        }
        Side {
            objectName: "newImage"
            title: images.source.newImageTitle
            info: images.source.newImageInfo
            picture: images.source.newImage
        }
    }

    Item {
        visible: images.overlaid && images.hasBoth
        implicitHeight: Math.min(images.frame.height, images.maximumHeight)
        Layout.fillWidth: true
        Layout.fillHeight: true

        ImageView {
            anchors.fill: parent
            frame: images.frame
            image: images.source.oldImage
            to: slider.position
        }
        ImageView {
            id: overlay

            objectName: "overlay"
            anchors.fill: parent
            frame: images.frame
            image: images.source.newImage
            from: slider.position
        }
        Rectangle {
            x: overlay.place.x + slider.position * overlay.place.width - 1
            y: overlay.place.y
            width: 2
            height: overlay.place.height
            color: Kirigami.Theme.highlightColor
        }
    }
    RowLayout {
        visible: images.overlaid && images.hasBoth
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            text: images.source.oldImageTitle
        }
        QQC2.Slider {
            id: slider

            objectName: "imageSlider"
            Layout.fillWidth: true
            value: 0.5
            Accessible.name: i18n("How much is seen of the old picture")
        }
        QQC2.Label {
            text: images.source.newImageTitle
        }
    }
}
