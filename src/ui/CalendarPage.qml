import QtQuick

// The calendar of episodes for the series in the library: a month at a
// time, and beside it (under it on a narrow page) the episodes of the day
// picked, or the month's from today on. Arrow keys move between days, Enter
// goes to a day's episodes (or turns to its month), Page Up and Page Down
// turn the month.
Item {
    id: page
    objectName: "calendarPage"
    required property Item nav
    function takeFocus() { days.forceActiveFocus() }

    readonly property var today: calendar.today
    property int year: today.getFullYear()
    property int month: today.getMonth() + 1
    property int picked: -1   // a day of the month shown, or -1
    // The app's language decides the names and the week's first day.
    readonly property var locale: Qt.locale(languages.current === "en" ? Qt.locale().name : languages.current)
    // The cells are asked for again at each calendar.changed().
    property int turn: 0
    Connections { target: calendar; function onChanged() { page.turn++ } }
    readonly property var shownCells: page.turn >= 0 ? calendar.month(year, month, locale.firstDayOfWeek) : []

    readonly property bool wide: width >= Theme.s(860)
    onVisibleChanged: if (visible) calendar.refresh()
    Component.onCompleted: if (visible) calendar.refresh()

    function turnMonth(step) {
        const to = new Date(year, month - 1 + step, 1)
        year = to.getFullYear()
        month = to.getMonth() + 1
        picked = -1
        days.currentIndex = 7
    }
    function goToday() {
        year = today.getFullYear()
        month = today.getMonth() + 1
        picked = -1
        days.currentIndex = Math.max(0, shownCells.findIndex(c => c.today))
    }
    // What the list shows: [{date, episodes}], for the picked day, or for
    // the days of this month (from today on, in the month we are in).
    readonly property var listed: {
        if (picked >= 0) return [shownCells[picked]]
        const now = shownCells.findIndex(c => c.today && c.inMonth)
        return shownCells.filter((c, i) => c.inMonth && i >= now && c.episodes.length > 0)
    }
    readonly property var rows: {
        const out = []
        listed.forEach(d => d.episodes.forEach((e, i) => out.push({ date: d.date, first: i === 0, episode: e })))
        return out
    }
    function number(e) { return e.season > 0 ? qsTr("S%1 E%2").arg(e.season).arg(e.episode) : qsTr("Special") }
    function open(e) { library.openNext(e.key, e.videoId) }

    Item {
        id: top
        anchors.left: parent.left
        width: page.wide ? days.width : parent.width
        height: Theme.s(44)
        PageTitle {
            anchors { left: parent.left; verticalCenter: parent.verticalCenter; right: turners.left; rightMargin: Theme.s(8) }
            objectName: "calendarMonth"
            text: page.locale.standaloneMonthName(page.month - 1) + " " + page.year
            font.pixelSize: Theme.s(24)
        }
        Row {
            id: turners
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: Theme.s(4)
            Muted { anchors.verticalCenter: parent.verticalCenter; visible: calendar.loading; text: qsTr("Checking…"); rightPadding: Theme.s(8); leftPadding: rightPadding }
            IconButton { anchors.verticalCenter: parent.verticalCenter; objectName: "calendarBack"; iconName: "back"; takesFocus: true; tip: qsTr("Previous month"); onClicked: page.turnMonth(-1) }
            AppButton { anchors.verticalCenter: parent.verticalCenter; objectName: "calendarToday"; text: qsTr("Today"); onClicked: page.goToday() }
            IconButton { anchors.verticalCenter: parent.verticalCenter; objectName: "calendarNext"; iconName: "chevronRight"; takesFocus: true; tip: qsTr("Next month"); onClicked: page.turnMonth(1) }
        }
    }
    Row {
        id: weekdays
        anchors { left: parent.left; top: top.bottom; topMargin: Theme.s(8) }
        Repeater {
            model: 7
            PlainText {
                required property int index
                width: days.cellWidth
                horizontalAlignment: Text.AlignHCenter
                text: page.locale.dayName((page.locale.firstDayOfWeek + index) % 7, Locale.ShortFormat)
                color: Theme.muted
                font.pixelSize: Theme.smallSize
                elide: Text.ElideRight
            }
        }
    }
    GridView {
        id: days
        objectName: "calendarDays"
        anchors { left: parent.left; top: weekdays.bottom; topMargin: Theme.s(6) }
        width: cellWidth * 7
        height: cellHeight * 6
        // Names in the cells when they fit; else dots.
        readonly property bool named: cellWidth >= Theme.s(84)
        cellWidth: Math.floor((page.wide ? page.width * 0.64 : page.width) / 7)
        cellHeight: page.wide ? Math.floor((page.height - y - Theme.s(12)) / 6)
                              : named ? Math.min(Theme.s(76), Math.floor(page.height * 0.58 / 6)) : Theme.s(46)
        interactive: false
        activeFocusOnTab: true
        keyNavigationEnabled: true
        currentIndex: 7
        Component.onCompleted: page.goToday()
        model: 42   // the cells stay; what they show changes
        delegate: Item {
            id: cell
            required property int index
            readonly property var day: page.shownCells[index] ?? ({ day: "", episodes: [] })
            readonly property bool current: GridView.isCurrentItem && days.activeFocus && !Theme.quietFocus
            readonly property bool chosen: page.picked === index
            width: days.cellWidth
            height: days.cellHeight
            opacity: day.inMonth ? 1 : 0.4
            Accessible.role: Accessible.Button
            Accessible.name: day.date ? day.date.toLocaleDateString(page.locale) + ", " + qsTr("%n episode(s)", "", day.episodes.length) : ""
            Rectangle {
                anchors { fill: parent; margins: Theme.s(2) }
                radius: Theme.s(8)
                color: cell.current && Theme.tenFoot ? Theme.fillHover : cell.chosen ? Theme.raised : dayHover.hovered ? Theme.fill : Theme.card
                border.width: cell.current || cell.chosen ? Theme.s(2) : 0
                border.color: Theme.accent
                clip: true
                Rectangle {
                    id: number
                    anchors { top: parent.top; margins: Theme.s(4) }
                    anchors.left: days.named ? parent.left : undefined
                    anchors.horizontalCenter: days.named ? undefined : parent.horizontalCenter
                    width: Theme.s(22); height: width
                    radius: width / 2
                    color: cell.day.today ? Theme.accent : "transparent"
                    PlainText {
                        anchors.centerIn: parent
                        text: cell.day.day
                        color: cell.day.today ? Theme.accentText : Theme.text
                        font.pixelSize: Theme.smallSize
                        font.weight: cell.day.today ? Font.Bold : Font.Normal
                    }
                }
                Row {
                    visible: !days.named
                    anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Theme.s(5) }
                    spacing: Theme.s(3)
                    Repeater {
                        model: Math.min(3, cell.day.episodes.length)
                        Rectangle { width: Theme.s(5); height: width; radius: width / 2; color: Theme.accent }
                    }
                }
                Column {
                    id: names
                    visible: days.named
                    anchors { left: parent.left; right: parent.right; top: number.bottom; margins: Theme.s(5); topMargin: Theme.s(2) }
                    readonly property real line: Theme.s(17)
                    // One line for each show, however many of its episodes come out that day.
                    readonly property var shows: {
                        const by = {}, out = []
                        cell.day.episodes.forEach(e => {
                            if (!by[e.key]) out.push(by[e.key] = { name: e.show, watched: true })
                            by[e.key].watched = by[e.key].watched && e.watched
                        })
                        return out
                    }
                    readonly property int room: Math.max(1, Math.floor((cell.height - Theme.s(36)) / line))
                    readonly property int fit: shows.length <= room ? shows.length : room - 1
                    Repeater {
                        model: names.shows.slice(0, names.fit)
                        PlainText {
                            required property var modelData
                            width: names.width
                            height: names.line
                            text: modelData.name
                            color: modelData.watched ? Theme.muted : Theme.link
                            font.pixelSize: Theme.s(12)
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                    }
                    PlainText {
                        visible: names.shows.length > names.fit
                        width: names.width
                        text: qsTr("+%1 more").arg(names.shows.length - names.fit)
                        color: Theme.muted
                        font.pixelSize: Theme.s(12)
                        elide: Text.ElideRight
                    }
                }
                HoverHandler { id: dayHover }
                TapHandler { onTapped: { days.currentIndex = cell.index; days.pick(cell.index) } }
            }
        }
        // Picks a day (again: back to the month); a day of the month before
        // or after turns the page to it.
        function pick(index) {
            const day = page.shownCells[index]
            if (!day) return
            if (!day.inMonth) {
                page.turnMonth(index < 14 ? -1 : 1)
                const there = page.shownCells.findIndex(c => c.inMonth && c.day === day.day)
                currentIndex = there
                page.picked = there
            } else page.picked = page.picked === index ? -1 : index
        }
        function enter() {
            if (page.picked !== currentIndex) pick(currentIndex)
            if (page.rows.length > 0) { list.currentIndex = 0; list.forceActiveFocus() }
        }
        Keys.onReturnPressed: enter()
        Keys.onEnterPressed: enter()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_PageUp) page.turnMonth(-1)
            else if (event.key === Qt.Key_PageDown) page.turnMonth(1)
            else return
            event.accepted = true
        }
    }
    ListView {
        id: list
        objectName: "calendarList"
        anchors { left: page.wide ? days.right : parent.left; leftMargin: (page.wide ? Theme.s(22) : 0) - Theme.rowLiftRoom
                  right: parent.right; rightMargin: -Theme.rowLiftRoom
                  top: page.wide ? parent.top : days.bottom; topMargin: page.wide ? 0 : Theme.s(10); bottom: parent.bottom }
        clip: true
        activeFocusOnTab: count > 0
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        bottomMargin: Theme.s(16)
        model: page.rows
        Keys.onReturnPressed: if (page.rows[currentIndex]) page.open(page.rows[currentIndex].episode)
        Keys.onEnterPressed: if (page.rows[currentIndex]) page.open(page.rows[currentIndex].episode)
        delegate: Column {
            id: row
            required property var modelData
            required property int index
            readonly property var episode: modelData.episode
            readonly property bool current: ListView.isCurrentItem && list.activeFocus
            width: ListView.view.width
            Heading {
                visible: row.modelData.first
                leftPadding: Theme.rowLiftRoom; rightPadding: leftPadding
                topPadding: row.index > 0 ? Theme.s(12) : Theme.s(4)
                bottomPadding: Theme.s(6)
                width: parent.width
                font.pixelSize: Theme.bodySize
                text: row.modelData.date.toLocaleDateString(page.locale, Locale.LongFormat)
            }
            ListCard {
                id: card
                objectName: "calendarEpisode"
                x: Theme.rowLiftRoom
                width: parent.width - Theme.rowLiftRoom * 2
                height: Theme.s(74)
                lit: Theme.tenFoot && row.current
                ringed: row.current
                color: lit ? Theme.text : rowHover.hovered ? Theme.fill : Theme.card
                RoundedArtwork {
                    id: poster
                    anchors { left: parent.left; leftMargin: Theme.s(8); verticalCenter: parent.verticalCenter }
                    width: Theme.s(39); height: Theme.s(58)
                    radius: Theme.s(6)
                    color: Theme.fill
                    source: row.episode.poster
                }
                Column {
                    anchors { left: poster.right; leftMargin: Theme.s(12); right: tick.left; rightMargin: Theme.s(8); verticalCenter: parent.verticalCenter }
                    spacing: Theme.s(3)
                    PlainText {
                        width: parent.width
                        text: row.episode.show
                        color: card.ink
                        font.pixelSize: Theme.bodySize
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Muted {
                        width: parent.width
                        text: page.number(row.episode) + (row.episode.title ? " · " + row.episode.title : "")
                        color: card.dim
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                }
                Icon {
                    id: tick
                    anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
                    visible: row.episode.watched
                    width: visible ? Theme.s(18) : 0
                    name: "check"; size: Theme.s(18); color: Theme.accent
                }
                HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: { list.currentIndex = row.index; page.open(row.episode) } }
            }
            Item { width: 1; height: Theme.s(6) }
        }
        Muted {
            visible: list.count === 0
            width: list.width - Theme.s(16)
            y: Theme.s(8)
            leftPadding: Theme.rowLiftRoom; rightPadding: leftPadding
            text: calendar.showCount === 0 ? qsTr("Add series to your library, and their new episodes show up here.")
                : calendar.loading ? qsTr("Asking your add-ons for episode dates…")
                : page.picked >= 0 ? qsTr("No episodes on this day.") : qsTr("No more episodes this month.")
        }
        footer: Muted {
            visible: calendar.failed > 0 && !calendar.loading
            width: list.width
            height: visible ? implicitHeight : 0
            leftPadding: Theme.rowLiftRoom; rightPadding: leftPadding
            text: qsTr("%n series could not be checked now.", "", calendar.failed)
        }
    }
}
