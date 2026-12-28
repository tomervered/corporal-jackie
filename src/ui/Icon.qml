import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import "Icons.js" as Icons

// A line icon drawn from SVG path data on a 24 × 24 grid, so it stays sharp
// at any size and takes any colour. One family for the whole app: the side
// bar, the player bar and the buttons.
Item {
    id: icon
    // The arrows point the way the layout reads.
    readonly property bool turned: LayoutMirroring.enabled && ["back", "chevronRight", "arrowLeft", "stripesLeft", "stripesRight"].includes(name)
    transform: Scale { origin.x: icon.width / 2; xScale: icon.turned ? -1 : 1 }
    property string name
    property color color: Theme.text
    property real size: Theme.s(20)
    implicitWidth: size
    implicitHeight: size
    // Recent Qt draws the curves with antialiasing directly, without a
    // multisampled framebuffer per icon. Keep the Qt 6.4 fallback.
    // OpenGL ES 2 (a Mali-450 in the Mi Box S, Tomer, 2026-12-25) draws no
    // curve-renderer icon at all, and may have no multisampling: there the
    // icon is drawn at twice its size into its layer and scaled down.
    readonly property bool weakGpu: GraphicsInfo.api === GraphicsInfo.OpenGL
        && GraphicsInfo.renderableType === GraphicsInfo.SurfaceFormatOpenGLES && GraphicsInfo.majorVersion < 3
    readonly property real layerScale: weakGpu ? 2 : 1
    layer.enabled: (!shape.usesCurveRenderer || weakGpu) && GraphicsInfo.api !== GraphicsInfo.Software
    layer.samples: weakGpu ? 0 : 4
    layer.smooth: true
    layer.textureSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio * layerScale), Math.ceil(size * Screen.devicePixelRatio * layerScale))

    readonly property var path: Icons.paths[name] || ["", false]

    Shape {
        id: shape
        readonly property bool usesCurveRenderer: "preferredRendererType" in shape
        // A binding: the graphics API is known only once the window shows.
        // (A Binding element with a target: Qt 6.4 has no such property.)
        Binding {
            target: shape.usesCurveRenderer ? shape : null
            property: "preferredRendererType"
            value: icon.weakGpu ? Shape.GeometryRenderer : Shape.CurveRenderer
        }
        width: 24
        height: 24
        scale: icon.size / 24
        transformOrigin: Item.TopLeft
        ShapePath {
            strokeColor: icon.path[1] ? "transparent" : icon.color
            strokeWidth: icon.path[1] ? 0 : 1.75
            fillColor: icon.path[1] ? icon.color : "transparent"
            fillRule: ShapePath.OddEvenFill
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: icon.path[0] }
        }
        ShapePath {
            strokeWidth: -1
            fillColor: icon.path.length > 2 ? icon.color : "transparent"
            PathSvg { path: icon.path.length > 2 ? icon.path[2] : "" }
        }
    }
}
