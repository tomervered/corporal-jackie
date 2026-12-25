import QtQuick
import QtQuick.Templates as T

// The bare pop-up (see AbstractButton). A modal one dims the page.
T.Popup {
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset, contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset, contentHeight + topPadding + bottomPadding)
    T.Overlay.modal: Rectangle { color: "#80000000" }
}
