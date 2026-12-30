import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import io.github.sabriunal.civi
import org.kde.kirigami as Kirigami

// The old and the new picture: beside each other, on top of each other with a slider, or only
// where they differ
ColumnLayout {
    id: images

    enum Mode { Beside, Overlaid, Difference }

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
    property int mode: ImageDiff.Beside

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
    component ModeButton: QQC2.Button {
        required property int mode

        checkable: true
        checked: images.mode === mode
        focusPolicy: Qt.TabFocus
        onClicked: {
            images.mode = mode;
            checked = Qt.binding(() => images.mode === mode);
        }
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

        ModeButton {
            objectName: "imagesBeside"
            text: i18n("Side by Side")
            mode: ImageDiff.Beside
        }
        ModeButton {
            objectName: "imagesOverlaid"
            text: i18n("Overlaid")
            mode: ImageDiff.Overlaid
        }
        ModeButton {
            objectName: "imagesDifference"
            text: i18n("Difference")
            mode: ImageDiff.Difference
        }
    }

    RowLayout {
        visible: images.mode === ImageDiff.Beside || !images.hasBoth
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
        visible: images.mode === ImageDiff.Overlaid && images.hasBoth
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
        visible: images.mode === ImageDiff.Overlaid && images.hasBoth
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

    // Not made before it is wanted, because that takes a while for large pictures
    Loader {
        active: images.mode === ImageDiff.Difference && images.hasBoth
        visible: active
        Layout.fillWidth: true
        Layout.fillHeight: true

        sourceComponent: ColumnLayout {
            spacing: Kirigami.Units.smallSpacing

            Picture {
                id: difference

                objectName: "imageDifference"
                image: images.source.oldImage
                other: images.source.newImage
                Accessible.role: Accessible.Graphic
                Accessible.name: i18n("Difference")
                Accessible.description: hint.text
            }
            Title {
                id: hint

                objectName: "differenceHint"
                text: difference.isSame ? i18n("Both pictures look the same") : i18n("Black is what is the same in both pictures")
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
