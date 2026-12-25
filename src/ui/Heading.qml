import QtQuick

// The title of a section of a page.
PlainText {
    color: Theme.text
    font.pixelSize: Theme.headingSize
    font.weight: Theme.tenFoot ? Font.Bold : Font.DemiBold
    elide: Text.ElideRight
}
