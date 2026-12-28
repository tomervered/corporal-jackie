#pragma once
// What nearly every file of the app uses, so that each does not list it again:
// the common parts of C++ and of Qt's core, the log, assign() and the one-line
// properties. Every header includes this, itself or through another; parts used
// in one place (Quick, Network, libtorrent, mpv) stay in the file that uses them.
//
// Fixed text is written u"words"_s (a QString) or "words"_L1 (to compare with
// or look up); both are made by the compiler and cost nothing at run time.

#include "Assign.h"
#include "Logging.h"
#include "Property.h"
#include "Words.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QLocale>
#include <QMap>
#include <QMetaEnum>
#include <QObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <concepts>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;
