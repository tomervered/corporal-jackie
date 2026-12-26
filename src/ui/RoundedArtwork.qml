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
    // Plain pictures, no shader: the software renderer, and with the poster
    // effects off (a TV box: a shader for each poster is a draw call for
    // each, and more work per pixel). The corners are square then.
    readonly property bool plain: software || !Theme.posterEffects

    // Only until the picture is there: under it, it would be painted for nothing.
    Rectangle {
        anchors.fill: parent
        visible: art.plain && art.status !== Image.Ready
        radius: art.software ? art.radius : 0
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
    // The light version decodes big art (a details page's backdrop) at
    // 1280 px at most: half the memory and upload of a full HD picture.
    readonly property int neededWidth: Math.min(Theme.lightVersion ? 1280 : 1e9, Math.ceil(art.width * Screen.devicePixelRatio / 32) * 32)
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
        visible: art.plain && art.front === 0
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
        visible: art.plain && art.front === 1
        fillMode: art.fillMode
        cache: art.cache
        sourceSize.width: art.widthB
        source: art.widthB > 0 ? art.source : ""
        asynchronous: true
        onStatusChanged: if (status === Image.Ready && art.widthB > 0) art.swapTo(1)
    }

    // What is drawn besides the plain picture, made only when there is
    // some: a TV box makes ten of these on a press of the remote.
    Loader {
        anchors.fill: parent
        active: !art.plain || art.software || art.highlight > 0 || art.progress > 0
        sourceComponent: art.plain ? overlay : shaded
    }
    Component {
        id: shaded
        ShaderEffect {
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
    }
    Component {
        id: overlay
        Item {
            Rectangle {
                anchors.fill: parent
                visible: art.highlight > 0
                radius: art.software ? art.radius : 0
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
            Loader {
                anchors.fill: parent
                active: art.software && art.backdrop.a === 1
                sourceComponent: CornerMask { radius: art.radius; color: art.backdrop }
            }
        }
    }
}
