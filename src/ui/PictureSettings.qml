import QtQuick
import "Format.js" as Format

SettingsGroup {
    title: "Picture"
    SettingSwitch {
        title: "Hardware decoding"
        detail: "Uses the GPU to decode the video. Disable if playback shows visual glitches."
        enabledHere: session.supports("HardwareDecoding")
        checked: session.hardwareDecoding
        onToggled: on => session.hardwareDecoding = on
    }
    SettingSwitch {
        visible: Qt.platform.os === "windows"
        objectName: "nativeVideoToggle"
        title: "Lighter video drawing"
        detail: (preferences.nativeVideoRestartNeeded ? "Restart the app to switch. " : "")
              + "The video gets a window of its own under the controls, which takes about half the graphics power. Turn it off if the picture or the controls misbehave."
        checked: preferences.nativeVideo
        onToggled: on => preferences.nativeVideo = on
    }
    // Laptops with two graphics cards (Windows): which one the app runs on.
    SettingChoice {
        visible: graphics.canChoose
        title: "Graphics Card"
        detail: (graphics.restartNeeded ? "Restart the app to switch. " : "")
              + "Power saving: " + graphics.savingName + ". High performance: " + graphics.performanceName + "."
              + (graphics.activeName !== "" ? " Now running on " + graphics.activeName + "." : "")
        options: [["auto", "Automatic"], ["saving", "Power saving"], ["performance", "High performance"]]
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
        visible: Theme.pictureEffects && session.upscalers.length + graphics.otherCardUpscalers.length > 1
        title: "Upscaling"
        detail: session.upscaler === "off"
              ? "Sharpens videos smaller than your screen. Snapdragon GSR and AMD CAS are the lightest, for weak graphics chips; AMD FSR is sharper; Anime4K is for cartoons and anime. Off uses no extra memory or graphics power."
              : "Uses extra graphics power while a video plays. Turn it off if playback stutters on this computer."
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
        title: "Restart to switch graphics card"
        detail: upscalerChoice.pickedElsewhere !== ""
              ? Format.upscalerLabel(upscalerChoice.pickedElsewhere) + " runs on another graphics card here; the app moves to it when it starts again, and stays there while it is picked."
              : "The graphics card changes when the app starts again."
        AppButton { objectName: "restartForCard"; text: "Restart now"; onClicked: graphics.restartApp() }
    }
    SettingSwitch {
        visible: Theme.pictureEffects && session.upscalers.indexOf("intel") >= 0
        objectName: "intelVsrCopybackToggle"
        title: "Intel VSR compatibility mode"
        detail: "Prevents tearing and visual artifacts on some displays at the cost of performance. Enabled by default. If upscaling causes stuttering, disable this option or switch to AMD FSR."
        checked: session.intelVsrCopyback
        onToggled: on => session.intelVsrCopyback = on
    }
    SettingChoice {
        visible: Theme.pictureEffects && session.upscaler !== "off"
        title: "Upscale Resolution"
        options: Format.upscaleTargets
        value: session.upscaleHeight
        onPicked: v => session.upscaleHeight = v
    }
    SettingSwitch {
        visible: Theme.pictureEffects && session.upscalers.length > 1
        objectName: "upscalerBadgeToggle"
        title: "Show upscaling indicator."
        detail: "Display upscaling status in the top-left corner of the video."
        checked: preferences.showUpscalerBadge
        onToggled: on => preferences.showUpscalerBadge = on
    }
    SettingNote { text: "Press I during playback to view dropped and late frame statistics." }
}
