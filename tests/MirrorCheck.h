#pragma once
// Finds what does not turn with the page. Hebrew reads from the right, so
// every part of a page has to stand where a mirror would put it. The page is
// measured, turned in place (same words, so the same sizes) and measured
// again. A list of what stands wrong comes back, empty when all is right:
// only the outermost part is named, not what is in it.

#include <QHash>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStringList>
#include <QTest>

#include <cmath>
#include <functional>

namespace cj::test {

// Holds the app's Theme in its property `theme`.
inline QObject* themeOf(QQmlEngine& engine)
{
    QQmlComponent component(&engine);
    component.setData("import QtQml\nQtObject { property QtObject theme: Theme }", QUrl(QStringLiteral("qrc:/CorporalJackie/ThemeOf.qml")));
    return component.create();
}

inline QStringList notMirrored(QQuickWindow* window, QQuickItem* page, QObject* theme)
{
    // Drawings turn, or do not, as a whole; a list makes its rows anew.
    auto whole = [](QQuickItem* item) {
        const QByteArray type = item->metaObject()->className();
        return type.startsWith("Icon_") || type.startsWith("AppField") || type.startsWith("AppSwitch")
            || item->inherits("QQuickImage") || item->inherits("QQuickText") || type.startsWith("SubtitlePreview");
    };
    auto seen = [](QQuickItem* item) { return item->isVisible() && item->width() > 1.5 && item->height() > 0.5; };
    auto place = [](QQuickItem* item) { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); };
    QHash<QQuickItem*, QRectF> before;
    std::function<void(QQuickItem*)> measure = [&](QQuickItem* item) {
        if (!seen(item))
            return;
        before.insert(item, place(item));
        if (!whole(item))
            for (QQuickItem* child : item->childItems())
                measure(child);
    };
    measure(page);
    theme->setProperty("rtl", true);
    QTest::qWait(400);
    QStringList wrong;
    const double width = window->width();
    std::function<void(QQuickItem*, const QString&)> compare = [&](QQuickItem* item, const QString& path) {
        if (!seen(item))
            return;
        const QString name = path + QLatin1Char('/')
            + (item->objectName().isEmpty() ? QString::fromLatin1(item->metaObject()->className()).section(QLatin1String("_QML"), 0, 0)
                                            : item->objectName());
        const auto was = before.constFind(item);
        // (A list moves its content on its own: only what is in it counts.)
        const bool content = item->parentItem() && item->parentItem()->inherits("QQuickFlickable");
        // (How far a film is fills from the left everywhere, as the player's bar.)
        const bool fill = item->inherits("QQuickRectangle") && item->parentItem()->inherits("QQuickRectangle")
            && item->x() == 0 && item->height() == item->parentItem()->height();
        if (was != before.constEnd() && !content && !fill) {
            const QRectF now = place(item);
            const double wanted = width - was->right();
            if (std::abs(now.x() - wanted) > 1.6 && was->right() > 0 && was->left() < width) {
                wrong << QStringLiteral("%1 \"%2\": x %3, a mirror has it at %4 (%5 wide)")
                             .arg(name.section(QLatin1Char('/'), -5), item->property("text").toString().left(30))
                             .arg(now.x(), 0, 'f', 1).arg(wanted, 0, 'f', 1).arg(now.width(), 0, 'f', 1);
                return;
            }
        }
        if (!whole(item))
            for (QQuickItem* child : item->childItems())
                compare(child, name);
    };
    compare(page, {});
    theme->setProperty("rtl", false);
    QTest::qWait(400);
    return wrong;
}

// The words of a page that do not fit their place and end in "…".
inline QStringList cutShort(QQuickItem* page)
{
    QStringList out;
    if (!page->isVisible())
        return out;
    if (page->property("truncated").toBool())
        out << page->property("text").toString().left(60);
    for (QQuickItem* child : page->childItems())
        out += cutShort(child);
    return out;
}

} // namespace cj::test
