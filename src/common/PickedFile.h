#pragma once
// A file the person picked in a file window: a local file, or on an Android
// phone a document ("content:"), which QFile opens by its whole link.

#include <QString>
#include <QUrl>

namespace cj {

inline bool isPickedFile(const QUrl& url)
{
    return url.isLocalFile() || url.scheme() == QLatin1String("content");
}

// What QFile opens.
inline QString pickedPath(const QUrl& url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString(QUrl::FullyEncoded);
}

} // namespace cj
