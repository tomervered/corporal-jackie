#include "WriteFile.h"

#include <QFile>
#include <QSaveFile>

namespace cj {

QString writeFile(const QString& path, const QByteArray& bytes)
{
    // An Android document: its folder is not ours, so no copy beside it.
    if (path.startsWith(QLatin1String("content:"))) {
        QFile document(path);
        const bool saved = document.open(QIODevice::WriteOnly | QIODevice::Truncate) && document.write(bytes) == bytes.size()
            && document.flush();
        return saved ? QString() : document.errorString();
    }
    QSaveFile file(path);
    const bool saved = file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
    return saved ? QString() : file.errorString();
}

} // namespace cj
