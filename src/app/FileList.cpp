#include "FileList.h"

#include "FilePicker.h"

#include <QDate>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QRegularExpression>

#ifdef Q_OS_ANDROID
#include "AndroidSupport.h"
#endif

namespace cj {
namespace {

// "Videos (*.mkv *.mp4)" -> {"*.mkv", "*.mp4"}; "*" for all files.
QStringList patternsOf(const QString& filter)
{
    static const QRegularExpression inside(QStringLiteral("\\(([^)]*)\\)"));
    return inside.match(filter).captured(1).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

bool mayRead()
{
#ifdef Q_OS_ANDROID
    return androidStorageAllowed();
#else
    return true;
#endif
}

} // namespace

FileList::FileList(QObject* parent)
    : QObject(parent)
{
    // Back from Android's own page, where the person allowed the files.
    const auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
    if (!app)
        return;   // a test with no window
    connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && isOpen())
            enter(m_folder);
    });
}

void FileList::show(FilePicker* picker)
{
    if (isOpen())
        close();
    m_picker = picker;
    m_title = picker->title();
    // The page that asked may go away under the list.
    connect(picker, &QObject::destroyed, this, [this, picker] {
        if (m_picker == picker)
            close();
    });
    m_folder.clear();
    enter(m_lastFolder);
    emit openChanged();
}

void FileList::enter(const QString& folder)
{
    m_drives = m_fixedDrives;
    if (m_drives.isEmpty()) {
#ifdef Q_OS_ANDROID
        const auto drives = androidDrives();
        for (const auto& [name, path] : drives)
            m_drives.append({name, path});
#else
        m_drives.append({QStringLiteral("Home"), QDir::homePath()});
#endif
    }
    // A USB stick may be gone since.
    m_folder = !driveOf(folder).isEmpty() && QFileInfo(folder).isDir() ? folder : QString();
    if (m_folder.isEmpty() && m_drives.size() == 1)
        m_folder = m_drives.first().path;
    fill();
}

QString FileList::driveOf(const QString& path) const
{
    for (const Drive& drive : m_drives)
        if (path == drive.path || path.startsWith(drive.path + QLatin1Char('/')))
            return drive.path;
    return {};
}

void FileList::fill()
{
    m_rows.clear();
    m_paths.clear();
    m_note.clear();
    const auto add = [this](const char* kind, const QString& name, const QString& detail, const QString& path) {
        m_rows.append(QVariantMap{{QStringLiteral("kind"), QString::fromLatin1(kind)},
                                  {QStringLiteral("name"), name}, {QStringLiteral("detail"), detail}});
        m_paths.append(path);
    };
    const bool allowed = mayRead();
    if (!allowed)
        add("access", QStringLiteral("Allow access to files"),
            QStringLiteral("Android hides the files on this device until you allow it."), {});

    if (m_folder.isEmpty()) {
        for (const Drive& drive : std::as_const(m_drives))
            add("folder", drive.name, {}, drive.path);
        emit rowsChanged();
        return;
    }

    if (m_picker->mode() == FilePicker::Folder)
        add("take", QStringLiteral("Use this folder"), {}, m_folder);
    if (m_picker->mode() == FilePicker::SaveFile) {
        const QString name = QStringLiteral("corporal-jackie-") + QDate::currentDate().toString(Qt::ISODate);
        const QUrl file = FilePicker::withSuffix(QUrl::fromLocalFile(QDir(m_folder).filePath(name)), m_picker->defaultSuffix());
        add("take", QStringLiteral("Save here"), file.fileName(), file.toLocalFile());
    }
    if (m_folder != driveOf(m_folder) || m_drives.size() > 1)
        add("up", QStringLiteral("Up"), {}, {});

    const QDir dir(m_folder);
    const auto sorting = QDir::Name | QDir::IgnoreCase;   // Android's libc has no locale sorting
    const QFileInfoList folders = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, sorting);
    for (const QFileInfo& info : folders)
        add("folder", info.fileName(), {}, info.filePath());
    if (m_picker->mode() == FilePicker::OpenFile) {
        const QStringList filters = m_picker->nameFilters();
        const QStringList patterns = filters.isEmpty() ? QStringList() : patternsOf(filters.first());
        const QFileInfoList files = dir.entryInfoList(patterns, QDir::Files, sorting);
        for (const QFileInfo& info : files)
            add("file", info.fileName(), QLocale().formattedDataSize(info.size()), info.filePath());
        if (files.isEmpty() && folders.isEmpty() && allowed)
            m_note = QStringLiteral("No files of this kind here: ") + patterns.join(QLatin1Char(' '));
    }
    emit rowsChanged();
}

void FileList::choose(int row)
{
    if (!isOpen() || row < 0 || row >= m_rows.size())
        return;
    const QString kind = m_rows.at(row).toMap().value(QStringLiteral("kind")).toString();
    const QString path = m_paths.at(row);
    if (kind == QLatin1String("access")) {
#ifdef Q_OS_ANDROID
        askAndroidStorage();
#endif
    } else if (kind == QLatin1String("up")) {
        back();
    } else if (kind == QLatin1String("folder")) {
        enter(path);
    } else {
        m_lastFolder = m_folder;
        FilePicker* picker = m_picker;
        close();
        picker->take(QUrl::fromLocalFile(path));
    }
}

void FileList::back()
{
    if (m_folder.isEmpty() || (m_drives.size() == 1 && m_folder == m_drives.first().path)) {
        close();
        return;
    }
    if (m_folder == driveOf(m_folder)) {
        m_folder.clear();
        fill();
    } else {
        enter(QFileInfo(m_folder).path());
    }
}

void FileList::close()
{
    if (!m_picker)
        return;
    disconnect(m_picker, nullptr, this, nullptr);
    m_picker = nullptr;
    m_rows.clear();
    m_paths.clear();
    emit openChanged();
    emit rowsChanged();
}

} // namespace cj
