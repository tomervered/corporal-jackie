#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>

#include <memory>

class QPlatformFileDialogHelper;

namespace cj {

class FileList;

// The system's own file dialog (the `FilePicker` QML type): opens a file,
// names a file to save, or picks a folder. Qt Quick Dialogs does the same but
// brings its own drawn dialogs and every Qt control style with it; this asks
// the same Qt platform code for the system dialog and nothing else. An Android
// TV has no such dialog: there the app's own FileList answers.
class FilePicker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Mode mode MEMBER m_mode)
    Q_PROPERTY(QString title MEMBER m_title)
    // As "Videos (*.mkv *.mp4)"; the first is the one chosen.
    Q_PROPERTY(QStringList nameFilters MEMBER m_nameFilters)
    // Added to a saved file's name when it has none.
    Q_PROPERTY(QString defaultSuffix MEMBER m_defaultSuffix)
    Q_PROPERTY(QUrl selected READ selected NOTIFY accepted)

public:
    enum Mode { OpenFile, SaveFile, Folder };
    Q_ENUM(Mode)

    explicit FilePicker(QObject* parent = nullptr);
    ~FilePicker() override;

    Mode mode() const { return m_mode; }
    QString title() const { return m_title; }
    QStringList nameFilters() const { return m_nameFilters; }
    QString defaultSuffix() const { return m_defaultSuffix; }
    QUrl selected() const { return m_selected; }

    // Every picker opens this list from now on (a TV); null: the system's.
    static void setList(FileList* list) { s_list = list; }
    // The answer from the list.
    void take(const QUrl& file);

    Q_INVOKABLE void open();

    // `file` with `suffix` added when its name has none. A document picked on
    // Android ("content:") keeps the name the system gave it.
    static QUrl withSuffix(const QUrl& file, const QString& suffix);

signals:
    void accepted();

private:
    void finish(bool taken);

    static FileList* s_list;

    Mode m_mode = OpenFile;
    QString m_title;
    QStringList m_nameFilters;
    QString m_defaultSuffix;
    QUrl m_selected;
    bool m_open = false;
    std::unique_ptr<QPlatformFileDialogHelper> m_dialog;
};

} // namespace cj
