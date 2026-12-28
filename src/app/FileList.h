#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>

namespace cj {

class FilePicker;

// A TV's file window. Android TV has none: Android's own opens a page that
// says "You don't have an app that can do this" (a Mi Box, 2026-12-25). So a
// FilePicker on a TV shows this list (FileListPopup.qml) over the page or the
// video, made for a remote: one list, where the folders, the files and
// what can be done here ("Use this folder") are all rows.
class FileList : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(QString title READ title NOTIFY openChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY rowsChanged)   // "" = the list of drives
    // {kind, name, detail}; kind: access, take, up, folder, file.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(QString note READ note NOTIFY rowsChanged)       // said under a list with nothing to pick

public:
    explicit FileList(QObject* parent = nullptr);

    bool isOpen() const { return m_picker != nullptr; }
    QString title() const { return m_title; }
    QString folder() const { return m_folder; }
    QVariantList rows() const { return m_rows; }
    QString note() const { return m_note; }

    void show(FilePicker* picker);

    Q_INVOKABLE void choose(int row);
    Q_INVOKABLE void back();     // a folder up; from the drives, closed
    Q_INVOKABLE void close();    // nothing picked

    struct Drive {
        QString name;
        QString path;
    };
    // The drives to start from. Tests set their own.
    void setDrives(const QList<Drive>& drives) { m_fixedDrives = drives; }

signals:
    void openChanged();
    void rowsChanged();

private:
    void enter(const QString& folder);
    void fill();
    QString driveOf(const QString& path) const;

    FilePicker* m_picker = nullptr;   // the FilePicker being answered
    QString m_title;
    QString m_folder;
    QString m_lastFolder;          // the next pick starts here
    QVariantList m_rows;
    QStringList m_paths;           // each row's folder or file
    QString m_note;
    QList<Drive> m_drives;
    QList<Drive> m_fixedDrives;
};

} // namespace cj
