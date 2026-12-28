#include "FilePicker.h"

#include "FileList.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQuickItem>
#include <QQuickWindow>

// Qt's private headers. Every system the app ships for has them; a Linux
// development machine may not, and then no file dialog opens there.
#if __has_include(<qpa/qplatformdialoghelper.h>)
#include <private/qguiapplication_p.h>
#include <qpa/qplatformdialoghelper.h>
#include <qpa/qplatformtheme.h>
#define CJ_SYSTEM_FILE_DIALOG 1
#elif !defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
#error "Qt's private headers (Qt6::GuiPrivate) are needed for the file dialogs"
#else
class QPlatformFileDialogHelper {};
#endif

namespace cj {

FileList* FilePicker::s_list = nullptr;

FilePicker::FilePicker(QObject* parent)
    : QObject(parent)
{
}

FilePicker::~FilePicker() = default;

QUrl FilePicker::withSuffix(const QUrl& file, const QString& suffix)
{
    if (!file.isLocalFile() || suffix.isEmpty() || file.fileName().contains(QLatin1Char('.')))
        return file;
    QUrl named = file;
    named.setPath(file.path() + QLatin1Char('.') + suffix);
    return named;
}

void FilePicker::open()
{
    if (m_open)
        return;
    if (s_list) {
        s_list->show(this);
        return;
    }
#ifdef CJ_SYSTEM_FILE_DIALOG
    if (!m_dialog) {
        QPlatformTheme* theme = QGuiApplicationPrivate::platformTheme();
        QPlatformDialogHelper* made = theme && theme->usePlatformNativeDialog(QPlatformTheme::FileDialog)
            ? theme->createPlatformDialogHelper(QPlatformTheme::FileDialog) : nullptr;
        m_dialog.reset(qobject_cast<QPlatformFileDialogHelper*>(made));
        if (m_dialog) {
            connect(m_dialog.get(), &QPlatformDialogHelper::accept, this, [this] { finish(true); });
            connect(m_dialog.get(), &QPlatformDialogHelper::reject, this, [this] { finish(false); });
        } else {
            delete made;
        }
    }
    if (m_dialog) {
        const auto options = QFileDialogOptions::create();
        options->setWindowTitle(m_title);
        options->setAcceptMode(m_mode == SaveFile ? QFileDialogOptions::AcceptSave : QFileDialogOptions::AcceptOpen);
        options->setFileMode(m_mode == Folder ? QFileDialogOptions::Directory
                             : m_mode == SaveFile ? QFileDialogOptions::AnyFile : QFileDialogOptions::ExistingFile);
        options->setOption(QFileDialogOptions::ShowDirsOnly, m_mode == Folder);
        options->setNameFilters(m_nameFilters);
        options->setDefaultSuffix(m_defaultSuffix);
        if (!m_nameFilters.isEmpty())
            options->setInitiallySelectedNameFilter(m_nameFilters.first());
        m_dialog->setOptions(options);
        if (!m_nameFilters.isEmpty())
            m_dialog->selectNameFilter(m_nameFilters.first());

        const auto* item = qobject_cast<QQuickItem*>(parent());
        QWindow* window = item ? item->window() : qobject_cast<QWindow*>(parent());
        m_open = m_dialog->show(Qt::Dialog, Qt::WindowModal, window ? window : QGuiApplication::focusWindow());
        if (m_open)
            return;
    }
#endif
    qWarning("This system has no file dialog for \"%s\"", qPrintable(m_title));
}

void FilePicker::take(const QUrl& file)
{
    m_selected = file;
    emit accepted();
}

void FilePicker::finish(bool taken)
{
    if (!m_open)
        return;
    m_open = false;
#ifdef CJ_SYSTEM_FILE_DIALOG
    const QList<QUrl> files = taken ? m_dialog->selectedFiles() : QList<QUrl>();
    m_dialog->hide();
    if (files.isEmpty())
        return;
    take(m_mode == SaveFile ? withSuffix(files.first(), m_defaultSuffix) : files.first());
#else
    Q_UNUSED(taken)
#endif
}

} // namespace cj
