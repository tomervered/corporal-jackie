#pragma once
// The media server a Cast device reads from, while casting a torrent, a
// local file, a file inside an archive, a Usenet post or a web link that
// needs credentials. (A plain web link goes to the device as it is.)
//
// It is not a general server:
// - It listens only while casting, on the one local address the device
//   reaches this computer by, and answers only that device's address.
// - Every path starts with a random 128-bit token made for this item; any
//   other path is a 404, and the token changes with every item.
// - It serves the current item's files and nothing else: no listing, no
//   paths on disk, no other torrents.
// - Credentials for a web link stay here: the device asks this server, this
//   server asks the link's own server (ScopedHttp's rules).
//
// Each request runs on a thread of its own with blocking reads, at most
// kMaxConnections at once (a device opens two or three).

#include "ByteReader.h"

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QMutex>
#include <QTcpServer>
#include <QUrl>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace cj::cast {

class CastServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit CastServer(QObject* parent = nullptr);
    ~CastServer() override;

    // Listens for `device`, on the local address that reaches it.
    bool start(const QHostAddress& device);
    void stop();
    bool running() const { return isListening(); }
    QHostAddress device() const { return m_device; }

    // Forgets every published file and starts a new token.
    void clear();

    // A file at <token>/<name>. `open` makes a reader at its start; the
    // server makes more (clone(), else open()) for parallel requests.
    // `first`, when given, is a reader already open (from `open`).
    QUrl publish(const QString& name, const QByteArray& contentType, std::function<ByteReaderPtr()> open,
                 ByteReaderPtr first = nullptr);
    // Small text (a WebVTT subtitle) at <token>/<name>.
    QUrl publishText(const QString& name, const QByteArray& contentType, const QByteArray& body);
    // Everything under <token>/<prefix>/: `open` gets the rest of the path
    // (with its query) and makes a reader for it. For an HLS playlist whose
    // segments sit beside it.
    QUrl publishTree(const QString& prefix, const QByteArray& contentType,
                     std::function<ByteReaderPtr(const QString& rest)> open, const QString& first);

    static constexpr int kMaxConnections = 8;

    // The MIME type for a file name, for the device's player.
    static QByteArray contentTypeFor(const QString& fileName);
    // The local address this computer reaches `device` from.
    static QHostAddress localAddressFor(const QHostAddress& device);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    struct Entry
    {
        QByteArray contentType;
        QByteArray text;  // publishText
        std::function<ByteReaderPtr()> open;
        std::function<ByteReaderPtr(const QString&)> openTree;
        std::mutex mutex;
        std::vector<ByteReaderPtr> idle;  // readers a finished request left
        ByteReaderPtr prototype;          // clone()d for more readers
        ByteReaderPtr take();
        void giveBack(ByteReaderPtr r);
    };
    using EntryPtr = std::shared_ptr<Entry>;

    void serve(qintptr descriptor, std::shared_ptr<std::atomic<bool>> stopping);
    EntryPtr find(const QString& path, QString* rest) const;
    QUrl urlFor(const QString& path) const;

    QHostAddress m_device;
    QHostAddress m_local;
    mutable std::mutex m_mutex;  // guards the members below
    QString m_token;
    QHash<QString, EntryPtr> m_entries;  // path after the token -> entry
    QHash<QString, EntryPtr> m_trees;    // prefix -> entry
    std::vector<ByteReader*> m_active;   // readers being served, to cancel on stop()
    std::vector<std::thread> m_threads;
    std::shared_ptr<std::atomic<bool>> m_stopping;
    std::atomic<int> m_connections{0};
};

} // namespace cj::cast
