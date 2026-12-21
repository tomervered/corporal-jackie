import QtQuick
import QtQuick.Controls.Basic

// The title of a section of a page.
Text {
    textFormat: Text.PlainText
    color: Theme.text
    font.pixelSize: Theme.headingSize
    font.weight: Theme.tenFoot ? Font.Bold : Font.DemiBold
    elide: Text.ElideRight
}
