import QtQuick

// Sample the decoded image directly. Each card needs only its image texture.
Item {
    id: art
    property url source
    property real radius: Theme.posterRadius
    property color color: "transparent"
    property color backdrop: "transparent"
    property real progress: -1
    property real highlight: 0
    readonly property bool software: GraphicsInfo.api === GraphicsInfo.Software

    Rectangle {
        anchors.fill: parent
        visible: art.software
        radius: art.radius
        color: art.color
    }
    // The picture is decoded at about its shown width. A new decode empties
    // an Image until it is done, which made every poster blink while the
    // window was resized (the interface scale and the poster widths change
    // many times a second). So there are two Images: the one on screen keeps
    // its decode (stretched) while the other decodes the new width, and they
    // swap once it is ready. A new decode starts 300 ms after the size stops
    // changing, and only if the picture grew by more than a quarter or shrank
    // to under half, in steps of 32 px. The idle Image holds nothing.
    // Was: one Image with sourceSize.width bound to art.width x the
    // device pixel ratio.
    property int fillMode: Image.PreserveAspectCrop
    property bool cache: true
    readonly property int neededWidth: Math.ceil(art.width * Screen.devicePixelRatio / 32) * 32
    property int front: 0          // which Image is on screen
    property int widthA: 0         // 0 = holds nothing
    property int widthB: 0
    readonly property Image image: front === 0 ? imageA : imageB
    readonly property int status: image.status
    function settleDecode() {
        if (neededWidth <= 0) return
        if (widthA <= 0 && widthB <= 0) { front = 0; widthA = neededWidth }   // first layout: at once
        else redecode.restart()
    }
    onNeededWidthChanged: settleDecode()
    Component.onCompleted: settleDecode()
    Timer {
        id: redecode
        interval: 300
        onTriggered: {
            const shown = art.front === 0 ? art.widthA : art.widthB
            if (art.neededWidth <= shown * 1.25 && art.neededWidth >= shown * 0.5) return
            if (art.front === 0) art.widthB = art.neededWidth
            else art.widthA = art.neededWidth
        }
    }
    // The other one is ready: show it and let the old decode go.
    function swapTo(which) {
        if (which === front) return
        front = which
        if (which === 0) widthB = 0
        else widthA = 0
    }
    Image {
        id: imageA
        anchors.fill: parent
        visible: art.software && art.front === 0
        fillMode: art.fillMode
        cache: art.cache
        sourceSize.width: art.widthA
        // Nothing is decoded before a width is set: 0 would mean full size.
        source: art.widthA > 0 ? art.source : ""
        asynchronous: true
        onStatusChanged: if (status === Image.Ready && art.widthA > 0) art.swapTo(0)
    }
    Image {
        id: imageB
        anchors.fill: parent
        visible: art.software && art.front === 1
        fillMode: art.fillMode
        cache: art.cache
        sourceSize.width: art.widthB
        source: art.widthB > 0 ? art.source : ""
        asynchronous: true
        onStatusChanged: if (status === Image.Ready && art.widthB > 0) art.swapTo(1)
    }

    ShaderEffect {
        anchors.fill: parent
        visible: !art.software
        property Item source: art.image
        property size artSize: Qt.size(art.width, art.height)
        property size imageScale: Qt.size(art.width / Math.max(1, art.image.paintedWidth),
                                          art.height / Math.max(1, art.image.paintedHeight))
        property real cornerRadius: art.radius
        property color background: art.color
        property color accent: art.progress > 0 ? Theme.accent : "transparent"
        property real progress: Math.min(1, art.progress)
        property real highlight: art.highlight
        property real imageReady: art.status === Image.Ready ? 1 : 0
        fragmentShader: "shaders/rounded-clip.frag.qsb"
    }

    Loader {
        anchors.fill: parent
        active: art.software
        sourceComponent: Item {
            Rectangle {
                anchors.fill: parent
                radius: art.radius
                color: "white"
                opacity: art.highlight
            }
            Rectangle {
                visible: art.progress > 0
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                height: Theme.s(4)
                color: "#a0000000"
                Rectangle { width: parent.width * Math.min(1, art.progress); height: parent.height; color: Theme.accent }
            }
            CornerMask { anchors.fill: parent; visible: art.backdrop.a === 1; radius: art.radius; color: art.backdrop }
        }
    }
}
