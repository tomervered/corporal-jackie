import QtQuick
import QtQuick.Shapes
import QtQuick.Window

// Rounds the corners of a picture: paints the four corners outside a
// rounded rectangle in the colour behind it. (Qt 6.4 has no mask effect
// without the compatibility module.) Lay it over the picture, the same size.
Shape {
    id: mask
    property real radius: Theme.s(10)
    property color color: Theme.canvas
    readonly property bool usesCurveRenderer: "preferredRendererType" in mask
    // OpenGL ES 2 (the Mi Box S's Mali-450) draws nothing with the curve
    // renderer and may have no multisampling: plain geometry there.
    readonly property bool weakGpu: GraphicsInfo.api === GraphicsInfo.OpenGL
        && GraphicsInfo.renderableType === GraphicsInfo.SurfaceFormatOpenGLES && GraphicsInfo.majorVersion < 3
    // (A Binding element with a target: Qt 6.4 has no such property.)
    Binding {
        target: mask.usesCurveRenderer ? mask : null
        property: "preferredRendererType"
        value: mask.weakGpu ? Shape.GeometryRenderer : Shape.CurveRenderer
    }
    // Qt 6.4 uses multisampling on the GPU. Recent Qt can draw the corners
    // directly, avoiding a full-card texture even on the large home header.
    layer.enabled: !usesCurveRenderer && !weakGpu && GraphicsInfo.api !== GraphicsInfo.Software
    layer.samples: 4
    layer.smooth: true
    layer.textureSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
    ShapePath {
        strokeWidth: -1
        fillColor: mask.color
        fillRule: ShapePath.OddEvenFill
        PathSvg {
            readonly property real w: mask.width
            readonly property real h: mask.height
            readonly property real r: Math.min(mask.radius, w / 2, h / 2)
            path: "M0 0H" + w + "V" + h + "H0Z"
                + "M" + r + " 0H" + (w - r) + "A" + r + " " + r + " 0 0 1 " + w + " " + r
                + "V" + (h - r) + "A" + r + " " + r + " 0 0 1 " + (w - r) + " " + h
                + "H" + r + "A" + r + " " + r + " 0 0 1 0 " + (h - r)
                + "V" + r + "A" + r + " " + r + " 0 0 1 " + r + " 0Z"
        }
    }
}
