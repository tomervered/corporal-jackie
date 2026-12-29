import QtQuick

// Live TV: the channel guide of a Live TV add-on (one with a dated "tv"
// catalog, LiveGuide.h). A row a channel: its logo and name on the left,
// its programmes on a timeline from an hour ago to a day ahead, a line at
// now. A phone shows what is on now and next instead of the timeline. A
// click on a channel, or on one of its programmes, opens the channel's
// ways to play.
Item {
    id: livePage
    required property Item nav   // the Pages: openItem()
    function takeFocus() { channelList.forceActiveFocus() }

    readonly property bool narrow: nav.phone || width < Theme.s(620)
    readonly property real nameWidth: narrow ? width : Theme.s(nav.tv ? 260 : 210)
    readonly property real hourWidth: Theme.s(nav.tv ? 340 : 280)
    readonly property real rowHeight: Theme.s(narrow ? 76 : nav.tv ? 78 : 64)
    readonly property real span: liveGuide.windowEnd - liveGuide.windowStart
    readonly property real timelineWidth: span > 0 ? span / 3600000 * hourWidth : 0
    // How far the timeline is scrolled, shared by every row and the clock row.
    property real scrollX: 0
    readonly property real timelineView: Math.max(0, width - nameWidth)
    readonly property real maxScroll: Math.max(0, timelineWidth - timelineView)
    function xOf(ms) { return (ms - liveGuide.windowStart) / 3600000 * hourWidth }
    function scrollBy(dx) { scrollX = Math.max(0, Math.min(maxScroll, scrollX + dx)) }
    // Right to left (Hebrew), time runs from the right: every x mirrored in its parent.
    readonly property int ahead: Theme.rtl ? -1 : 1
    function mx(x, w, parentWidth) { return Theme.rtl ? parentWidth - x - w : x }
    // Now, a quarter of the way in.
    function scrollToNow() { scrollX = Math.max(0, Math.min(maxScroll, xOf(liveGuide.now) - timelineView / 4)) }

    function timeText(ms) { return Qt.formatTime(new Date(ms), Qt.locale().timeFormat(Locale.ShortFormat)) }
    function onNow(programmes) {
        const now = liveGuide.now
        for (let i = 0; i < programmes.length; ++i)
            if (programmes[i].start <= now && now < programmes[i].end) return programmes[i]
        return null
    }
    function upNext(programmes) {
        const now = liveGuide.now
        for (let i = 0; i < programmes.length; ++i)
            if (programmes[i].start > now) return programmes[i]
        return null
    }
    function open(index) { nav.openItem(() => liveGuide.openChannel(index)) }

    onVisibleChanged: liveGuide.active = visible
    Component.onCompleted: liveGuide.active = visible
    Component.onDestruction: liveGuide.active = false
    // A new guide (or the first): start at now.
    Connections {
        target: liveGuide
        function onChannelsChanged() { if (livePage.scrollX === 0) Qt.callLater(livePage.scrollToNow) }
    }

    Column {
        id: top
        width: parent.width
        spacing: Theme.s(10)
        // One guide per add-on catalog; a choice only when there are more.
        Flow {
            width: parent.width
            spacing: Theme.s(8)
            visible: liveGuide.guides.length > 1
            Repeater {
                model: liveGuide.guides
                Chip {
                    required property var modelData
                    required property int index
                    objectName: "liveGuide-" + index
                    text: modelData.name === modelData.addon ? modelData.name : modelData.name + " · " + modelData.addon
                    selected: index === liveGuide.guideIndex
                    onClicked: { livePage.scrollX = 0; liveGuide.openGuide(index) }
                }
            }
        }
        // The hours over the timeline; drag it (or scroll sideways) to move in time.
        Item {
            id: clockRow
            visible: !livePage.narrow && liveGuide.channels.length > 0
            width: parent.width
            height: Theme.s(28)
            clip: true
            Text {
                textFormat: Text.PlainText
                width: livePage.nameWidth - Theme.s(12)
                x: livePage.mx(0, width, parent.width)
                anchors.verticalCenter: parent.verticalCenter
                text: livePage.timeText(liveGuide.now)
                color: Theme.accent
                font.pixelSize: Theme.smallSize + 1
                font.weight: Font.DemiBold
            }
            Item {
                x: livePage.mx(livePage.nameWidth, width, parent.width)
                width: livePage.timelineView
                height: parent.height
                clip: true
                Repeater {
                    model: Math.ceil(livePage.span / 1800000)
                    Text {
                        required property int index
                        textFormat: Text.PlainText
                        x: livePage.mx(index * livePage.hourWidth / 2 - livePage.scrollX + Theme.s(4), width, parent.width)
                        anchors.verticalCenter: parent.verticalCenter
                        visible: x > -width && x < parent.width
                        text: livePage.timeText(liveGuide.windowStart + index * 1800000)
                        color: Theme.muted
                        font.pixelSize: Theme.smallSize
                    }
                }
                DragHandler {
                    target: null
                    xAxis.enabled: true
                    yAxis.enabled: false
                    property real startScroll: 0
                    onActiveChanged: if (active) startScroll = livePage.scrollX
                    onTranslationChanged: livePage.scrollX = Math.max(0, Math.min(livePage.maxScroll, startScroll - livePage.ahead * translation.x))
                }
            }
        }
    }

    ListView {
        id: channelList
        objectName: "liveChannels"
        anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: parent.bottom; topMargin: Theme.s(6) }
        clip: true
        model: liveGuide.channels
        spacing: Theme.s(4)
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        focus: true
        reuseItems: true
        cacheBuffer: Theme.s(400)
        ScrollBar.vertical: ScrollBar {}
        // Left and Right move the time half an hour; Enter opens the channel.
        Keys.onLeftPressed: event => { if (livePage.narrow) { event.accepted = false; return } livePage.scrollBy(-livePage.ahead * livePage.hourWidth / 2) }
        Keys.onRightPressed: event => { if (livePage.narrow) { event.accepted = false; return } livePage.scrollBy(livePage.ahead * livePage.hourWidth / 2) }
        Keys.onReturnPressed: livePage.open(currentIndex)
        Keys.onEnterPressed: livePage.open(currentIndex)
        WheelHandler {
            orientation: Qt.Horizontal
            onWheel: event => livePage.scrollBy(-livePage.ahead * (event.angleDelta.x || event.angleDelta.y) / 2)
            acceptedModifiers: Qt.NoModifier
            enabled: !livePage.narrow
        }
        WheelHandler {
            // Shift and the wheel: sideways in time, as in most guides.
            acceptedModifiers: Qt.ShiftModifier
            onWheel: event => livePage.scrollBy(-event.angleDelta.y / 2)
            enabled: !livePage.narrow
        }

        delegate: Item {
            id: row
            required property var modelData
            required property int index
            readonly property var current: livePage.onNow(modelData.programmes)
            readonly property var next: livePage.upNext(modelData.programmes)
            readonly property bool lit: ListView.isCurrentItem && channelList.activeFocus && !Theme.quietFocus
            objectName: "liveChannel"
            width: channelList.width - Theme.s(10)
            height: livePage.rowHeight
            Accessible.role: Accessible.Button
            Accessible.name: modelData.name + (current ? ", " + current.title : "")

            // The channel: logo and name (a phone: and what is on).
            ItemDelegate {
                id: channelCell
                x: livePage.mx(0, width, row.width)
                width: livePage.nameWidth - Theme.s(8)
                height: parent.height
                focusPolicy: Qt.NoFocus
                onClicked: { channelList.currentIndex = row.index; livePage.open(row.index) }
                background: Rectangle {
                    radius: Theme.s(10)
                    color: channelCell.down ? Theme.fillPressed : channelCell.hovered ? Theme.fill : Theme.card
                    border.width: row.lit ? Theme.s(2) : 0
                    border.color: Theme.accent
                }
                contentItem: Item {
                    Image {
                        id: logo
                        x: livePage.mx(Theme.s(10), width, parent.width)
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.s(44)
                        height: Theme.s(44)
                        source: row.modelData.logo
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        sourceSize.width: Theme.s(88)
                        sourceSize.height: Theme.s(88)
                        visible: status === Image.Ready
                    }
                    Text {
                        textFormat: Text.PlainText
                        anchors.centerIn: logo
                        visible: !logo.visible
                        text: row.modelData.name.slice(0, 2).toUpperCase()
                        color: Theme.muted
                        font.pixelSize: Theme.s(15)
                        font.weight: Font.Bold
                    }
                    Column {
                        anchors { left: logo.right; leftMargin: Theme.s(10); right: parent.right; rightMargin: Theme.s(10)
                                  verticalCenter: parent.verticalCenter }
                        spacing: Theme.s(2)
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            text: row.modelData.name
                            color: Theme.text
                            font.pixelSize: Theme.bodySize
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            visible: livePage.narrow && !!row.current
                            text: row.current ? qsTr("Now: %1").arg(row.current.title) : ""
                            color: Theme.text
                            font.pixelSize: Theme.smallSize + 1
                            elide: Text.ElideRight
                        }
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            visible: livePage.narrow && !!row.next
                            text: row.next ? livePage.timeText(row.next.start) + " · " + row.next.title : ""
                            color: Theme.muted
                            font.pixelSize: Theme.smallSize
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            // Its programmes on the timeline.
            Item {
                visible: !livePage.narrow
                x: livePage.mx(livePage.nameWidth, width, row.width)
                width: livePage.timelineView
                height: parent.height
                clip: true
                Repeater {
                    model: livePage.narrow ? [] : row.modelData.programmes
                    ItemDelegate {
                        id: block
                        required property var modelData
                        readonly property bool airing: modelData.start <= liveGuide.now && liveGuide.now < modelData.end
                        readonly property real startX: Math.max(0, livePage.xOf(modelData.start))
                        // Where it starts on the timeline, scrolled, before mirroring.
                        readonly property real along: startX - livePage.scrollX
                        x: livePage.mx(along, width, parent.width)
                        width: Math.max(Theme.s(4), livePage.xOf(modelData.end) - startX - Theme.s(3))
                        height: parent.height
                        visible: along + width > 0 && along < parent.width
                        focusPolicy: Qt.NoFocus
                        onClicked: { channelList.currentIndex = row.index; livePage.open(row.index) }
                        background: Rectangle {
                            radius: Theme.s(8)
                            color: block.down ? Theme.fillPressed : block.hovered ? Theme.fill
                                 : block.airing ? Theme.fade(Theme.accent, 0.22) : Theme.card
                            // Now, drawn under the programme's words so it never crosses them.
                            Rectangle {
                                readonly property real into: livePage.xOf(liveGuide.now) - block.startX
                                visible: block.airing
                                x: Theme.rtl ? parent.width - into - width : into
                                width: Theme.s(2)
                                height: parent.height
                                color: Theme.accent
                            }
                        }
                        contentItem: Column {
                            // The title stays in view while the programme's start is scrolled past.
                            leftPadding: Theme.s(10) + (Theme.rtl ? 0 : Math.max(0, -block.along))
                            rightPadding: Theme.s(8) + (Theme.rtl ? Math.max(0, -block.along) : 0)
                            spacing: Theme.s(2)
                            Text {
                                textFormat: Text.PlainText
                                width: block.width - parent.leftPadding - parent.rightPadding
                                text: block.modelData.title
                                color: Theme.text
                                font.pixelSize: Theme.smallSize + 1
                                font.weight: block.airing ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }
                            Text {
                                textFormat: Text.PlainText
                                width: block.width - parent.leftPadding - parent.rightPadding
                                text: livePage.timeText(block.modelData.start) + " – " + livePage.timeText(block.modelData.end)
                                color: Theme.muted
                                font.pixelSize: Theme.smallSize
                                elide: Text.ElideRight
                            }
                        }
                        Tip { text: block.modelData.overview; visible: block.hovered && text !== "" && !Theme.tenFoot }
                    }
                }
            }
        }
    }

    // Horizontal scroll bar for the timeline (a computer).
    Rectangle {
        visible: !livePage.narrow && livePage.maxScroll > 0 && liveGuide.channels.length > 0
        x: livePage.mx(livePage.nameWidth + (livePage.timelineView - width) * (livePage.scrollX / Math.max(1, livePage.maxScroll)),
                       width, parent.width)
        anchors.bottom: parent.bottom
        width: Math.max(Theme.s(40), livePage.timelineView * livePage.timelineView / Math.max(1, livePage.timelineWidth))
        height: Theme.s(4)
        radius: height / 2
        color: Theme.line
    }

    Muted {
        objectName: "liveEmpty"
        anchors.centerIn: channelList
        width: Math.min(parent.width - Theme.s(40), Theme.s(460))
        horizontalAlignment: Text.AlignHCenter
        visible: liveGuide.channels.length === 0
        text: liveGuide.loading ? qsTr("Loading the channel guide…")
            : liveGuide.error !== "" ? qsTr("The guide could not be loaded: %1").arg(liveGuide.error)
            : !liveGuide.available ? qsTr("Install a Live TV add-on with a channel guide to see what is on.")
            : qsTr("This guide has no channels right now.")
    }
}
