import QtQuick

// Text that shows its words as they are. Every text in the app is one of
// these: Qt's own Text takes words that start with a tag for HTML, and would
// load the pictures it names (README.md, "Text is plain text").
Text {
    textFormat: Text.PlainText
    // Read from the right (Hebrew), every text starts at that side, an
    // English title too. Otherwise a text starts where its own script does.
    horizontalAlignment: Theme.rtl ? Text.AlignLeft : undefined
}
