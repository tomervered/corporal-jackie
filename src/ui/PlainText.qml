import QtQuick

// Text that shows its words as they are. Every text in the app is one of
// these: Qt's own Text takes words that start with a tag for HTML, and would
// load the pictures it names (README.md, "Text is plain text").
Text { textFormat: Text.PlainText }
