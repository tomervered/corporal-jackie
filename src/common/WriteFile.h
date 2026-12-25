#pragma once
// Saves a file whole or not at all: a crash or a full disk leaves the old one.

#include <QByteArray>
#include <QString>

namespace cj {

// Empty when saved, else what went wrong.
QString writeFile(const QString& path, const QByteArray& bytes);

} // namespace cj
