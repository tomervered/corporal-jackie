#pragma once
// A file on this computer as a ByteReader.

#include "ByteReader.h"

#include <QFile>

#include <atomic>

namespace cj {

class FileReader : public ByteReader
{
public:
    explicit FileReader(const QString& path) : m_path(path), m_file(path) {}
    bool open() { return m_file.open(QIODevice::ReadOnly); }
    qint64 size() const override { return m_file.size(); }
    bool seek(qint64 offset) override { return m_file.seek(offset); }
    qint64 read(char* data, qint64 maxBytes) override { return m_cancelled ? -1 : m_file.read(data, maxBytes); }
    void cancel() override { m_cancelled = true; }
    QString error() const override { return m_file.errorString(); }
    ByteReaderPtr clone() const override
    {
        auto r = std::make_unique<FileReader>(m_path);
        return r->open() ? std::move(r) : nullptr;
    }
    // The file opened, or nullptr.
    static ByteReaderPtr openPath(const QString& path)
    {
        auto r = std::make_unique<FileReader>(path);
        return r->open() ? std::move(r) : nullptr;
    }

private:
    QString m_path;
    QFile m_file;
    std::atomic<bool> m_cancelled{false};
};

} // namespace cj
