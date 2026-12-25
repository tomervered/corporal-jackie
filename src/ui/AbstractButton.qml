import QtQuick
import QtQuick.Templates as T

// The bare button under every button of the app: as big as its content and
// background need, and no look of its own. The app draws all its controls
// itself, so it carries none of Qt's ready-made styles.
T.AbstractButton {
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
}
