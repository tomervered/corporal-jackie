import QtQuick
import QtQuick.Templates as T

// The bare row of a list (see AbstractButton): room around its content, and
// no look of its own.
T.ItemDelegate {
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, implicitContentHeight + topPadding + bottomPadding)
    padding: 12
}
