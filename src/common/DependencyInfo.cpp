#include "DependencyInfo.h"

#include <libtorrent/version.hpp>
#include <mpv/client.h>
#include <sqlite3.h>

namespace cj {

QList<DependencyVersion> dependencyVersions()
{
    const unsigned long mpvApi = mpv_client_api_version();
    return {
        {u"Qt"_s, QString::fromLatin1(qVersion())},
        {u"libmpv client API"_s, u"%1.%2"_s.arg(mpvApi >> 16).arg(mpvApi & 0xffff)},
        {u"libtorrent-rasterbar"_s, QString::fromLatin1(lt::version())},
        {u"SQLite"_s, QString::fromLatin1(sqlite3_libversion())},
    };
}

} // namespace cj
