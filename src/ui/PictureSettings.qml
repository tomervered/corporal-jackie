import QtQuick
import "Format.js" as Format

SettingsGroup {
    title: qsTr("Picture")
    SettingSwitch {
        title: qsTr("Hardware decoding")
        detail: qsTr("Uses the GPU to decode the video. Disable if playback shows visual glitches.")
        enabledHere: session.capabilities.includes("HardwareDecoding")
        checked: session.hardwareDecoding
        onToggled: on => session.hardwareDecoding = on
    }
    SettingSwitch {
        visible: Qt.platform.os === "windows"
        objectName: "nativeVideoToggle"
        title: qsTr("Lighter video drawing")
        detail: (preferences.nativeVideoRestartNeeded ? qsTr("Restart the app to switch. ") : "")
              + qsTr("The video gets a window of its own under the controls, which takes about half the graphics power. Turn it off if the picture or the controls misbehave.")
        checked: preferences.nativeVideo
        onToggled: on => preferences.nativeVideo = on
    }
    // Laptops with two graphics cards (Windows): which one the app runs on.
    SettingChoice {
        visible: graphics.canChoose
        title: qsTr("Graphics Card")
        detail: (graphics.restartNeeded ? qsTr("Restart the app to switch. ") : "")
              + qsTr("Power saving: %1. High performance: %2.").arg(graphics.savingName).arg(graphics.performanceName)
              + (graphics.activeName !== "" ? " " + qsTr("Now running on %1.").arg(graphics.activeName) : "")
        options: [["auto", qsTr("Automatic")], ["saving", qsTr("Power saving")], ["performance", qsTr("High performance")]]
        value: graphics.preference
        onPicked: v => graphics.preference = v
    }
    SettingNote {
        visible: graphics.vsrHint !== ""
        text: graphics.vsrHint
    }
    SettingChoice {
        id: upscalerChoice
        // An upscaler only the other card has: picked, the app moves there.
        property string pickedElsewhere: ""
        visible: Theme.upscaling && session.upscalers.length + graphics.otherCardUpscalers.length > 1
        title: qsTr("Upscaling")
        detail: session.upscaler === "off"
              ? qsTr("Sharpens videos smaller than your screen. Snapdragon GSR and AMD CAS are the lightest, for weak graphics chips; AMD FSR is sharper; Anime4K is for cartoons and anime. Off uses no extra memory or graphics power.")
              : qsTr("Uses extra graphics power while a video plays. Turn it off if playback stutters on this computer.")
        options: session.upscalers.concat(graphics.otherCardUpscalers).map(name => [name, Format.upscalerLabel(name)])
        value: pickedElsewhere !== "" ? pickedElsewhere : session.upscaler
        onPicked: v => {
            if (graphics.otherCardUpscalers.indexOf(v) >= 0) {
                pickedElsewhere = v
                graphics.pickUpscalerOnOtherCard(v)
            } else {
                pickedElsewhere = ""
                session.upscaler = v
            }
        }
    }
    SettingActions {
        visible: graphics.restartNeeded
        title: qsTr("Restart to switch graphics card")
        detail: upscalerChoice.pickedElsewhere !== ""
              ? qsTr("%1 runs on another graphics card here; the app moves to it when it starts again, and stays there while it is picked.").arg(Format.upscalerLabel(upscalerChoice.pickedElsewhere))
              : qsTr("The graphics card changes when the app starts again.")
        AppButton { objectName: "restartForCard"; text: qsTr("Restart now"); onClicked: graphics.restartApp() }
    }
    SettingSwitch {
        visible: Theme.upscaling && session.upscalers.indexOf("intel") >= 0
        objectName: "intelVsrCopybackToggle"
        title: qsTr("Intel VSR compatibility mode")
        detail: qsTr("Prevents tearing and visual artifacts on some displays at the cost of performance. Enabled by default. If upscaling causes stuttering, disable this option or switch to AMD FSR.")
        checked: session.intelVsrCopyback
        onToggled: on => session.intelVsrCopyback = on
    }
    SettingChoice {
        visible: Theme.upscaling && session.upscaler !== "off"
        title: qsTr("Upscale Resolution")
        options: Format.upscaleTargets()
        value: session.upscaleHeight
        onPicked: v => session.upscaleHeight = v
    }
    SettingSwitch {
        visible: Theme.upscaling && session.upscalers.length > 1
        objectName: "upscalerBadgeToggle"
        title: qsTr("Show upscaling indicator.")
        detail: qsTr("Display upscaling status in the top-left corner of the video.")
        checked: preferences.showUpscalerBadge
        onToggled: on => preferences.showUpscalerBadge = on
    }
    SettingNote { text: qsTr("Press I during playback to view dropped and late frame statistics.") }
}
