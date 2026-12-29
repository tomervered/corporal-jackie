import QtQuick
import "Format.js" as Format

// More picture settings: the shape (aspect ratio, crop), the upscaler's
// aim, and brightness, contrast, saturation, gamma and hue, each -100 to
// 100 with 0 as the video's own (mpv gets 40% of it: its 40 is the app's
// 100, see MpvPlayer::kEqualizerScale). Keys 1 to 8 move the same values
// (the sliders follow them). A double click on a slider puts it back to 0.
PlayerCard {
    id: card
    objectName: "picturePanel"
    visible: bar.openPanel === "picture"
    title: qsTr("More picture settings")
    canGoBack: true
    onBackRequested: bar.togglePanel("settings")

    // A row that opens its choices; one is open at a time.
    component Choices: PanelChoices {
        open: card.bar.openChoice === key
        onToggled: card.bar.openChoice = open ? "" : key
    }
    component PictureSlider: Item {
        id: pictureRow
        required property string name
        required property string label
        required property int amount
        width: parent ? parent.width : Theme.s(300)
        height: Theme.big ? Theme.s(62) : Theme.s(56)
        // A TV: the ringed slider's row turns white (Theme.playerFocus).
        readonly property bool lit: Theme.playerFocus === pictureSlider
        Rectangle { anchors.fill: parent; radius: Theme.s(7); color: Theme.pText; visible: pictureRow.lit }
        PlainText {
            anchors { left: parent.left; leftMargin: Theme.s(10); top: parent.top; topMargin: Theme.s(6) }
            text: pictureRow.label
            color: pictureRow.lit ? Theme.pCanvas : Theme.pText
            font.pixelSize: Theme.big ? Theme.s(16) : Theme.s(14)
        }
        PlainText {
            anchors { right: parent.right; rightMargin: Theme.s(10); top: parent.top; topMargin: Theme.s(6) }
            text: (pictureRow.amount > 0 ? "+" : "") + pictureRow.amount
            color: pictureRow.lit ? Theme.pCanvas : pictureRow.amount !== 0 ? Theme.accent : Theme.pMuted
            font.pixelSize: Theme.big ? Theme.s(16) : Theme.s(14)
        }
        Slider {
            id: pictureSlider
            readonly property bool tvLook: Theme.tenFoot
            objectName: pictureRow.name + "Slider"
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: Theme.s(4); rightMargin: Theme.s(4) }
            height: Theme.s(28)
            from: -100; to: 100; stepSize: 1
            value: pictureRow.amount
            focusPolicy: Qt.NoFocus
            Accessible.name: pictureRow.label
            onMoved: session.setEqualizer(pictureRow.name, Math.round(value))
            // No padding, and the line runs from the knob's centre at -100
            // to its centre at +100: the line and the knob end together.
            padding: 0
            readonly property real knobSize: Theme.s(14)
            background: Item {
                x: pictureSlider.knobSize / 2
                y: pictureSlider.height / 2 - height / 2
                width: pictureSlider.width - pictureSlider.knobSize
                height: Theme.s(4)
                Rectangle { anchors.fill: parent; radius: Theme.s(2); color: pictureRow.lit ? Theme.mix(Theme.pCanvas, Theme.pText, 0.3) : Theme.pLine }
                // Filled from the middle (0) to the value, either way.
                Rectangle {
                    x: Math.min(parent.width / 2, pictureSlider.visualPosition * parent.width)
                    width: Math.abs(pictureSlider.visualPosition - 0.5) * parent.width
                    height: parent.height
                    radius: Theme.s(2)
                    color: Theme.accent
                }
                Rectangle { x: parent.width / 2 - width / 2; y: -Theme.s(4); width: Theme.s(2); height: Theme.s(12); color: pictureRow.lit ? Theme.pCanvas : Theme.pText; opacity: 0.6 }
            }
            handle: SliderKnob {
                x: pictureSlider.visualPosition * (pictureSlider.width - pictureSlider.knobSize)
                y: pictureSlider.height / 2 - height / 2
                width: pictureSlider.knobSize
                scale: pictureSlider.pressed ? 1.15 : 1
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onDoubleTapped: session.setEqualizer(pictureRow.name, 0)
            }
        }
    }

    Choices {
        key: "aspect"
        label: qsTr("Aspect Ratio")
        enabled: session.capabilities.includes("AspectRatio")
        options: session.aspectRatios.map(r => [r, r === "" ? qsTr("Automatic") : r])
                 .concat(session.aspectRatios.indexOf(session.aspectRatio) < 0 ? [[session.aspectRatio, session.aspectRatio]] : [])
        current: session.aspectRatio
        onPicked: v => session.setAspectRatio(v)
    }
    Choices {
        key: "crop"
        label: qsTr("Crop")
        enabled: session.capabilities.includes("Crop") && !bar.pictureFixed
        options: session.crops.map(r => [r, r === "" ? qsTr("None") : r])
        current: session.crop
        onPicked: v => session.setCrop(v)
    }
    Choices {
        key: "upscaleTo"
        label: qsTr("Upscale Resolution")
        visible: Theme.upscaling && session.upscalers.length > 1
        enabled: session.upscaler !== "off"
        options: Format.upscaleTargets()
        current: session.upscaleHeight
        onPicked: v => session.upscaleHeight = v
    }
    CardLine {}
    CardNote {
        objectName: "pictureFixedNote"
        visible: bar.pictureFixed
        text: qsTr("This device shows a 4K video as it is. Crop and colours work up to 1080p.")
    }
    Column {
        width: parent.width
        enabled: session.capabilities.includes("VideoEqualizer") && !bar.pictureFixed
        opacity: enabled ? 1 : 0.45
        PictureSlider { name: "brightness"; label: qsTr("Brightness"); amount: session.brightness }
        PictureSlider { name: "contrast"; label: qsTr("Contrast"); amount: session.contrast }
        PictureSlider { name: "saturation"; label: qsTr("Saturation"); amount: session.saturation }
        PictureSlider { name: "gamma"; label: qsTr("Gamma"); amount: session.gamma }
        PictureSlider { name: "hue"; label: qsTr("Hue"); amount: session.hue }
    }
    CardLine {}
    PanelRow {
        objectName: "resetPictureAdjustments"
        label: qsTr("Reset Picture")
        enabled: bar.pictureChanged
        onClicked: {
            if (session.capabilities.includes("AspectRatio")) session.setAspectRatio("")
            if (session.capabilities.includes("Crop")) session.setCrop("")
            if (session.capabilities.includes("VideoEqualizer")) session.resetEqualizer()
        }
    }
}
