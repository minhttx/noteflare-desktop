#include "backend.h"

#include "api.h"
#include "crypto.h"
#include "markdown.h"
#include "merge.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLinearGradient>
#include <QMimeDatabase>
#include <QNetworkInformation>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QtConcurrent>

#include <openssl/crypto.h>

#include <algorithm>

namespace {

const QStringList kColors = {
    QStringLiteral("default"), QStringLiteral("sand"), QStringLiteral("sage"), QStringLiteral("sky"),
    QStringLiteral("lilac"),   QStringLiteral("rose"), QStringLiteral("clay"), QStringLiteral("slate"),
};

qint64 nowMs() {
    return QDateTime::currentMSecsSinceEpoch();
}

// A request that never reached the NoteFlare server. 0 is a transport
// failure; the gateway statuses are what a reverse proxy or Cloudflare Tunnel
// answers when the server behind it is down.
bool isConnectionFailure(int status) {
    // 0 is a dropped connection; 408 a stalled request; 502–504 a proxy that
    // can't reach the origin; 520–525 Cloudflare's origin errors.
    return status == 0 || status == 408 || (status >= 502 && status <= 504)
        || (status >= 520 && status <= 525);
}

QStringList unionLabels(const QStringList &mine, const QStringList &theirs) {
    QStringList out = mine;
    for (const QString &label : theirs)
        if (!out.contains(label))
            out.append(label);
    return out;
}

constexpr qint64 kMaxAttachmentBytes = 10 * 1024 * 1024;
constexpr int kMaxPreviewWidth = 640;

// Plain ASCII units, so an attachment's label reads the same in every language.
QString formatSize(qint64 bytes) {
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(qRound64(bytes / 1024.0));
    return QStringLiteral("%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
}

// Markdown link text can't contain brackets or line breaks.
QString attachmentLabel(const QString &text, const QString &fallback) {
    QString label = text;
    label.remove(QLatin1Char('['));
    label.remove(QLatin1Char(']'));
    label.replace(QLatin1Char('\n'), QLatin1Char(' '));
    label.replace(QLatin1Char('\r'), QLatin1Char(' '));
    label = label.trimmed();
    return label.isEmpty() ? fallback : label;
}

QString imageTypeForSuffix(const QString &suffix) {
    const QString s = suffix.toLower();
    if (s == QStringLiteral("png"))
        return QStringLiteral("image/png");
    if (s == QStringLiteral("jpg") || s == QStringLiteral("jpeg"))
        return QStringLiteral("image/jpeg");
    if (s == QStringLiteral("gif"))
        return QStringLiteral("image/gif");
    if (s == QStringLiteral("webp"))
        return QStringLiteral("image/webp");
    if (s == QStringLiteral("avif"))
        return QStringLiteral("image/avif");
    return {};
}

// Any image reference this app writes: ![alt](/api/blobs/<uuid>), with or
// without a server in front of the path.
const QRegularExpression &attachmentImageReference() {
    static const QRegularExpression re(QStringLiteral(
        "!\\[([^\\]]*)\\]\\(([^)]*/api/blobs/"
        "([0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}))\\)"));
    return re;
}

} // namespace

Backend::Backend(QObject *parent) : QObject(parent), m_api(new Api(this)) {
    m_noticeTimer = new QTimer(this);
    m_noticeTimer->setSingleShot(true);
    m_noticeTimer->setInterval(5000);
    connect(m_noticeTimer, &QTimer::timeout, this, [this] { setNotice(QString()); });

    // Notes changed on other devices show up on their own, but a draft being
    // edited is never overwritten by a background refresh.
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setInterval(60000);
    connect(m_refreshTimer, &QTimer::timeout, this, [this] {
        if (m_state == QStringLiteral("ready") && !m_saving && !m_refreshing && !m_demo
            && !m_offline)
            refresh();
    });
    m_refreshTimer->start();

    // When the machine itself goes offline, don't wait for a request to time
    // out: the Save button can ask for the passphrase right away. Coming back
    // online retries the server, and a success clears the offline flag.
    if (QNetworkInformation::loadDefaultBackend()) {
        if (QNetworkInformation *info = QNetworkInformation::instance()) {
            connect(info, &QNetworkInformation::reachabilityChanged, this,
                    [this](QNetworkInformation::Reachability reachability) {
                        if (m_demo || m_state != QStringLiteral("ready"))
                            return;
                        if (reachability == QNetworkInformation::Reachability::Disconnected) {
                            setOffline(true);
                            setTokenRejected(false);
                            setNotice(m_dirty
                                          ? tr("Offline. Your changes are kept on this device.")
                                          : tr("Can't reach the server. Showing your saved notes."));
                        } else if (m_offline) {
                            refresh();
                        }
                    });
        }
    }

    connect(m_api, &Api::meReceived, this, [this](const QJsonObject &me) {
        m_account = me.value("email").toString();
        m_canWrite = me.value("scope").toString() != QStringLiteral("read");
        m_attachments = me.value("attachments").toBool();
        m_hasVault = me.value("hasVault").toBool(true);
        emit accountChanged();
        emit canWriteChanged();
        emit attachmentsChanged();

        if (!m_hasVault) {
            setBusy(false);
            setState(QStringLiteral("setup"));
            setError(tr("This account has no vault yet. Set it up in the NoteFlare web app first."));
            m_gotMe = m_gotVault = false;
            return;
        }
        m_gotMe = true;
        maybeFinishConnection();
    });

    connect(m_api, &Api::vaultReceived, this, [this](const QJsonObject &vault) {
        QString why;
        if (vault.value("wrappedDek").toString().isEmpty()) {
            setBusy(false);
            setState(QStringLiteral("setup"));
            setError(tr("This account has no vault key. Set up NoteFlare in the web app first."));
            m_gotMe = m_gotVault = false;
            return;
        }
        if (!Crypto::validateKdf(vault.value("kdf").toObject(), why)) {
            setBusy(false);
            setState(QStringLiteral("setup"));
            setError(why);
            m_gotMe = m_gotVault = false;
            return;
        }
        m_vault = vault;
        m_gotVault = true;
        maybeFinishConnection();
    });

    connect(m_api, &Api::notesReceived, this, [this](const QJsonArray &array) {
        m_refreshing = false;
        const bool wasOffline = m_offline;
        setOffline(false);
        setTokenRejected(false);
        if (wasOffline)
            setNotice(tr("Back online"));

        QHash<QString, Note> next;
        for (const QJsonValue &value : array) {
            Note incoming = fromServer(value.toObject());
            if (incoming.id.isEmpty() || m_deletedIds.contains(incoming.id))
                continue;

            const auto existing = m_notes.constFind(incoming.id);
            if (existing != m_notes.constEnd() && existing->decrypted
                && existing->version == incoming.version) {
                // Unchanged on the server: keep the decoded text.
                Note keep = *existing;
                keep.pinned = incoming.pinned;
                keep.archived = incoming.archived;
                keep.trashedAt = incoming.trashedAt;
                keep.position = incoming.position;
                keep.updatedAt = incoming.updatedAt;
                keep.createdAt = incoming.createdAt;
                next.insert(incoming.id, keep);
            } else if (decrypt(incoming)) {
                next.insert(incoming.id, incoming);
            } else {
                incoming.title = tr("This note couldn't be decrypted");
                incoming.body.clear();
                incoming.decrypted = false;
                next.insert(incoming.id, incoming);
            }
        }

        // An unsaved note and a note being edited are not on the server yet
        // (or not as they are here); keep them across a refresh.
        if (!m_selectedId.isEmpty() && m_notes.contains(m_selectedId)) {
            const Note current = m_notes.value(m_selectedId);
            if (m_dirty || m_newNote || !next.contains(m_selectedId)) {
                next.insert(m_selectedId, current);
            } else if (const auto incoming = next.constFind(m_selectedId);
                       incoming != next.constEnd() && incoming->version != current.version) {
                // Changed elsewhere and no edits here: show the server's copy.
                loadDraft(*incoming);
                setNotice(tr("This note changed on another device."));
            }
        }

        m_notes = next;
        m_lastSync = nowMs();
        emit lastSyncChanged();
        emit notesChanged();

        if (m_selectedId.isEmpty() || !m_notes.contains(m_selectedId)) {
            if (!m_dirty) {
                clearSelection();
                selectFirstVisible();
            }
        }

        if (m_retryAfterReconnect) {
            m_retryAfterReconnect = false;
            if (m_state == QStringLiteral("ready") && m_dirty)
                saveNow();
        }
    });

    connect(m_api, &Api::saved, this, &Backend::finishSaved);
    connect(m_api, &Api::saveConflict, this, &Backend::onSaveConflict);
    connect(m_api, &Api::saveFailed, this, &Backend::onSaveFailed);

    connect(m_api, &Api::removed, this, [this](const QString &id) {
        setSaving(false);
        m_savingId.clear();
        m_deletedIds.insert(id);
        m_notes.remove(id);
        if (m_selectedId == id) {
            clearSelection();
            if (!m_emptyingTrash)
                selectFirstVisible();
        }
        emit notesChanged();
        if (m_emptyingTrash) {
            deleteNextTrashed();
            return;
        }
        setNotice(tr("Deleted forever"));
    });

    connect(m_api, &Api::blobUploaded, this, &Backend::onBlobUploaded);
    connect(m_api, &Api::blobUploadFailed, this, &Backend::onBlobUploadFailed);
    connect(m_api, &Api::blobDownloaded, this, &Backend::onBlobDownloaded);
    connect(m_api, &Api::blobDownloadFailed, this, [](const QString &) {
        // A preview that can't be fetched is simply not shown, and the id
        // stays in m_imageRequests so every keystroke doesn't retry it.
    });

    connect(m_api, &Api::shareCreated, this, &Backend::onShareCreated);
    connect(m_api, &Api::shareFailed, this, [this](const QString &, const QString &message, int status) {
        // The 403 case (tokens may not create links) is explained by the
        // dialog itself; other failures carry their own message.
        onShareFailed(status == 403 ? QString() : message);
    });

    connect(m_api, &Api::failed, this, [this](const QString &message, int status) {
        m_refreshing = false;
        if (m_emptyingTrash) {
            // A delete in the queue failed. Stop rather than hammering the
            // server; the notes that are left stay in the trash.
            if (status == 404) {
                // Another device already deleted this one; it is still gone,
                // so drop it and keep emptying.
                const QString id = m_savingId;
                m_deletedIds.insert(id);
                m_notes.remove(id);
                if (m_selectedId == id)
                    clearSelection();
                emit notesChanged();
                deleteNextTrashed();
                return;
            }
            m_emptyingTrash = false;
            m_emptyTrashQueue.clear();
            setSaving(false);
            m_savingId.clear();
            if (isConnectionFailure(status)) {
                setOffline(true);
                setTokenRejected(false);
                setNotice(tr("Can't reach the server. Showing your saved notes."));
            } else if (status == 401) {
                setTokenRejected(true);
                requireReconnect(message);
            } else {
                setError(message);
            }
            return;
        }
        if (m_reconnectingToken && m_state == QStringLiteral("reconnect")) {
            // The pasted token was refused too. Keep the reconnect screen and
            // the draft, and show the server's explanation.
            m_reconnectingToken = false;
            m_gotMe = m_gotVault = false;
            setBusy(false);
            setError(message);
            return;
        }
        if (m_state == QStringLiteral("connecting")) {
            m_gotMe = m_gotVault = false;
            setBusy(false);
            setState(QStringLiteral("setup"));
            setError(message);
            return;
        }
        if (status == 401 && m_state == QStringLiteral("ready")) {
            // The token or web session expired. Ask for the passphrase again
            // instead of locking: locking would throw away the draft the user
            // is in the middle of writing.
            setTokenRejected(true);
            requireReconnect(message);
            return;
        }
        if (isConnectionFailure(status) && m_state == QStringLiteral("ready")) {
            // The server can't be reached. Keep the draft and the editor open
            // so notes can still be written offline; pressing Save asks for
            // the passphrase and retries.
            setOffline(true);
            setTokenRejected(false);
            setError(QString());
            setNotice(m_dirty
                          ? tr("Offline. Your changes are kept on this device.")
                          : tr("Can't reach the server. Showing your saved notes."));
            return;
        }
        setError(message);
    });

    loadConfig();
    if (!m_url.isEmpty() && !m_token.isEmpty()) {
        m_pendingUrl = m_url;
        m_pendingToken = m_token;
        m_api->setEndpoint(m_url);
        m_api->setToken(m_token);
        m_state = QStringLiteral("connecting");
        m_busy = true;
        m_api->requestMe();
        m_api->requestVault();
    }
}

Backend::~Backend() {
    if (m_unlockWatcher) {
        m_unlockWatcher->cancel();
        m_unlockWatcher->waitForFinished();
    }
    if (!m_dek.isEmpty())
        OPENSSL_cleanse(m_dek.data(), m_dek.size());
}

QString Backend::configPath() const {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/noteflare/config.json");
}

void Backend::loadConfig() {
    QFile file(configPath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    m_url = object.value("url").toString();
    m_token = object.value("token").toString();
}

void Backend::deleteConfig() {
    QFile::remove(configPath());
}

namespace {
bool writeConfig(const QString &path, const QString &url, const QString &token, QString &error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(QJsonObject{{"url", url}, {"token", token}})
                   .toJson(QJsonDocument::Indented));
    // The token is a password: only the user may read the file.
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}
} // namespace

void Backend::setState(const QString &state) {
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void Backend::setBusy(bool busy) {
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void Backend::setSaving(bool saving) {
    if (m_saving == saving)
        return;
    m_saving = saving;
    emit savingChanged();
}

void Backend::setOffline(bool offline) {
    if (m_offline == offline)
        return;
    m_offline = offline;
    emit offlineChanged();
}

void Backend::setTokenRejected(bool rejected) {
    if (m_tokenRejected == rejected)
        return;
    m_tokenRejected = rejected;
    emit tokenRejectedChanged();
}

void Backend::setError(const QString &error) {
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void Backend::setNotice(const QString &notice) {
    if (m_notice == notice)
        return;
    m_notice = notice;
    emit noticeChanged();
    if (!notice.isEmpty())
        m_noticeTimer->start();
    else
        m_noticeTimer->stop();
}

void Backend::setDirty(bool dirty) {
    if (m_dirty == dirty)
        return;
    m_dirty = dirty;
    emit dirtyChanged();
}

QVariantList Backend::notes() const {
    QVariantList out;
    const QStringList ids = visibleIds();
    for (const QString &id : ids)
        out.append(row(m_notes.value(id)));
    return out;
}

QVariantList Backend::hashtags() const {
    struct Tag {
        QString name;
        int count = 0;
    };
    QHash<QString, Tag> grouped;
    for (auto it = m_notes.constBegin(); it != m_notes.constEnd(); ++it) {
        // A note in the trash should not advertise tags that no visible note
        // uses any more.
        if (it->trashedAt > 0)
            continue;
        for (const QString &label : it->labels) {
            const QString name = label.trimmed();
            if (name.isEmpty())
                continue;
            Tag &tag = grouped[name.toCaseFolded()];
            if (tag.name.isEmpty())
                tag.name = name;
            ++tag.count;
        }
    }

    QStringList keys = grouped.keys();
    std::sort(keys.begin(), keys.end(), [&grouped](const QString &a, const QString &b) {
        return QString::localeAwareCompare(grouped.value(a).name, grouped.value(b).name) < 0;
    });

    QVariantList out;
    for (const QString &key : keys) {
        const Tag &tag = grouped[key];
        out.append(QVariantMap{{"name", tag.name}, {"count", tag.count}});
    }
    return out;
}

int Backend::count() const {
    return visibleIds().size();
}

int Backend::trashCount() const {
    int count = 0;
    for (auto it = m_notes.constBegin(); it != m_notes.constEnd(); ++it)
        if (it->trashedAt > 0)
            ++count;
    return count;
}

QString Backend::draftTitle() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it == m_notes.constEnd() ? QString() : it->title;
}

QString Backend::draftBody() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it == m_notes.constEnd() ? QString() : it->body;
}

QString Backend::draftLabels() const {
    return m_labelsText;
}

QString Backend::draftColor() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it == m_notes.constEnd() ? QStringLiteral("default") : it->color;
}

bool Backend::draftPinned() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it != m_notes.constEnd() && it->pinned;
}

bool Backend::draftArchived() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it != m_notes.constEnd() && it->archived;
}

bool Backend::draftTrashed() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it != m_notes.constEnd() && it->trashedAt > 0;
}

bool Backend::selectedReadable() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it == m_notes.constEnd() || it->decrypted;
}

qint64 Backend::draftUpdatedAt() const {
    const auto it = m_notes.constFind(m_selectedId);
    return it == m_notes.constEnd() ? 0 : it->updatedAt;
}

void Backend::connectServer(const QString &url, const QString &token) {
    const QString root = Api::normalizeUrl(url);
    if (root.isEmpty()) {
        setError(tr("Enter the address of your NoteFlare server, like https://notes.example.com."));
        return;
    }
    const QString cleaned = token.trimmed();
    if (cleaned.isEmpty()) {
        setError(tr("Paste an API token from NoteFlare → Account → Integrations."));
        return;
    }

    // Connecting to a different server must not leave another vault's notes
    // or key in memory.
    abandonUnlock();
    if (!m_dek.isEmpty())
        OPENSSL_cleanse(m_dek.data(), m_dek.size());
    m_dek.clear();
    m_notes.clear();
    m_selectedId.clear();
    m_dirty = false;
    m_labelsText.clear();
    m_retryAfterReconnect = false;
    m_emptyingTrash = false;
    m_emptyTrashQueue.clear();
    m_deletedIds.clear();
    setNewNote(false);
    clearAttachmentCache();
    emit notesChanged();
    emit selectionChanged();
    emit draftChanged();
    emit dirtyChanged();

    m_pendingUrl = root;
    m_pendingToken = cleaned;
    m_gotMe = m_gotVault = false;
    m_hasVault = false;
    m_api->setEndpoint(root);
    m_api->setToken(cleaned);
    setError(QString());
    setOffline(false);
    setTokenRejected(false);
    m_reconnectingToken = false;
    setBusy(true);
    setState(QStringLiteral("connecting"));
    m_api->requestMe();
    m_api->requestVault();
}

void Backend::maybeFinishConnection() {
    if (!m_gotMe || !m_gotVault)
        return;

    const bool wasReconnect = m_reconnectingToken;
    m_reconnectingToken = false;

    m_url = m_pendingUrl;
    m_token = m_pendingToken;
    emit serverChanged();
    emit tokenChanged();

    QString why;
    const bool stored = writeConfig(configPath(), m_url, m_token, why);

    setBusy(false);
    setTokenRejected(false);
    setOffline(false);
    if (wasReconnect) {
        // A fresh token opened the server again. Keep the draft and let the
        // usual refresh-and-retry path save it.
        setState(QStringLiteral("ready"));
        m_retryAfterReconnect = true;
        setNotice(tr("Reconnected. Saving your note…"));
        setError(stored ? QString()
                        : tr("Connected, but the token couldn't be saved: %1").arg(why));
        refresh();
        return;
    }

    setState(QStringLiteral("locked"));
    setError(stored ? QString()
                    : tr("Connected, but the token couldn't be saved: %1").arg(why));
}

void Backend::unlock(const QString &passphrase) {
    if (m_state != QStringLiteral("locked") || m_busy)
        return;
    if (passphrase.isEmpty()) {
        setError(tr("Enter your NoteFlare passphrase."));
        return;
    }
    startUnlock(m_vault, passphrase, false);
}

void Backend::unlockWithRecoveryCode(const QString &code) {
    if (m_state != QStringLiteral("locked") || m_busy)
        return;
    if (Crypto::normalizeRecoveryCode(code).isEmpty()) {
        setError(tr("Enter the recovery code you saved when you set up NoteFlare."));
        return;
    }
    startUnlock(m_vault, code, true);
}

void Backend::reconnect(const QString &passphrase) {
    if (m_state != QStringLiteral("reconnect") || m_busy)
        return;
    if (passphrase.isEmpty()) {
        setError(tr("Enter your NoteFlare passphrase."));
        return;
    }
    startUnlock(m_vault, passphrase, false, true);
}

void Backend::reconnectWithRecoveryCode(const QString &code) {
    if (m_state != QStringLiteral("reconnect") || m_busy)
        return;
    if (Crypto::normalizeRecoveryCode(code).isEmpty()) {
        setError(tr("Enter the recovery code you saved when you set up NoteFlare."));
        return;
    }
    startUnlock(m_vault, code, true, true);
}

void Backend::reconnectWithToken(const QString &token) {
    if (m_state != QStringLiteral("reconnect") || m_busy)
        return;
    const QString cleaned = token.trimmed();
    if (cleaned.isEmpty()) {
        setError(tr("Paste an API token from NoteFlare → Account → Integrations."));
        return;
    }
    if (m_url.isEmpty()) {
        setError(tr("The server address is missing. Change the server and connect again."));
        return;
    }

    // The vault key and the draft stay in memory; only the token changes.
    m_pendingUrl = m_url;
    m_pendingToken = cleaned;
    m_gotMe = m_gotVault = false;
    m_hasVault = false;
    m_reconnectingToken = true;
    m_api->setEndpoint(m_url);
    m_api->setToken(cleaned);
    setError(QString());
    setBusy(true);
    m_api->requestMe();
    m_api->requestVault();
}

void Backend::requireReconnect(const QString &message) {
    if (m_demo || m_state == QStringLiteral("reconnect"))
        return;

    // Unlike lock(), this keeps m_dek, the decoded notes and the dirty draft.
    // The user has to prove the passphrase again, and the draft is saved as
    // soon as the connection comes back.
    m_refreshing = false;
    m_savingId.clear();
    setSaving(false);
    setBusy(false);
    setState(QStringLiteral("reconnect"));
    setError(message);
}

void Backend::stayOffline() {
    if (m_state != QStringLiteral("reconnect"))
        return;
    // The prompt was dismissed: go back to the editor with the draft, and let
    // the next explicit Save ask again. This is what makes editing offline
    // possible without throwing the note away.
    m_retryAfterReconnect = false;
    m_pendingSelect.clear();
    setOffline(true);
    setError(QString());
    setNotice(m_dirty ? tr("Offline. Your changes are kept on this device.")
                      : tr("Can't reach the server. Showing your saved notes."));
    setState(QStringLiteral("ready"));
}

void Backend::abandonUnlock() {
    if (!m_unlockWatcher)
        return;
    // A different vault is being connected. Clearing the pointer makes the
    // finished handler drop the derived key instead of unlocking this one.
    QFutureWatcher<UnlockResult> *watcher = m_unlockWatcher;
    m_unlockWatcher = nullptr;
    watcher->cancel();
}

void Backend::startUnlock(const QJsonObject &vault, const QString &secret, bool recovery,
                          bool reconnect) {
    setBusy(true);
    setError(QString());

    // Argon2id takes about a second on purpose; it runs off the GUI thread so
    // the window keeps drawing.
    auto *watcher = new QFutureWatcher<UnlockResult>(this);
    m_unlockWatcher = watcher;
    QFuture<UnlockResult> future = QtConcurrent::run([vault, secret, recovery] {
        UnlockResult result;
        result.ok = recovery ? Crypto::unlockWithRecoveryCode(vault, secret, result.dek, result.error)
                             : Crypto::unlockWithPassphrase(vault, secret, result.dek, result.error);
        return result;
    });
    connect(watcher, &QFutureWatcher<UnlockResult>::finished, this, [this, watcher, reconnect] {
        if (m_unlockWatcher != watcher) {
            watcher->deleteLater();
            return;
        }
        m_unlockWatcher = nullptr;
        const UnlockResult result = watcher->result();
        watcher->deleteLater();
        setBusy(false);

        if (!result.ok) {
            // A wrong passphrase leaves the draft and the reconnect screen
            // exactly where they were.
            setError(result.error);
            return;
        }
        if (!m_dek.isEmpty())
            OPENSSL_cleanse(m_dek.data(), m_dek.size());
        m_dek = result.dek;
        setOffline(false);
        setState(QStringLiteral("ready"));
        if (reconnect) {
            m_retryAfterReconnect = true;
            setNotice(tr("Reconnected. Saving your note…"));
        } else {
            setNotice(tr("Unlocked"));
        }
        refresh();
    });
    watcher->setFuture(future);
}

void Backend::lock() {
    abandonUnlock();
    if (!m_dek.isEmpty())
        OPENSSL_cleanse(m_dek.data(), m_dek.size());
    m_dek.clear();
    m_notes.clear();
    m_selectedId.clear();
    m_base = Note{};
    m_labelsText.clear();
    setNewNote(false);
    m_dirty = false;
    m_refreshing = false;
    m_retryAfterReconnect = false;
    m_emptyingTrash = false;
    m_emptyTrashQueue.clear();
    m_deletedIds.clear();
    setBusy(false);
    setSaving(false);
    setOffline(false);
    setTokenRejected(false);
    m_reconnectingToken = false;
    setState(QStringLiteral("locked"));
    clearAttachmentCache();
    emit notesChanged();
    emit selectionChanged();
    emit draftChanged();
    emit dirtyChanged();
}

void Backend::changeServer() {
    abandonUnlock();
    if (!m_dek.isEmpty())
        OPENSSL_cleanse(m_dek.data(), m_dek.size());
    m_dek.clear();
    m_notes.clear();
    m_selectedId.clear();
    m_base = Note{};
    m_labelsText.clear();
    setNewNote(false);
    m_dirty = false;
    m_vault = QJsonObject();
    m_account.clear();
    m_retryAfterReconnect = false;
    m_emptyingTrash = false;
    m_emptyTrashQueue.clear();
    m_deletedIds.clear();
    emit accountChanged();
    deleteConfig();
    setError(QString());
    setNotice(QString());
    setBusy(false);
    setSaving(false);
    setOffline(false);
    setTokenRejected(false);
    m_reconnectingToken = false;
    setState(QStringLiteral("setup"));
    clearAttachmentCache();
    emit notesChanged();
    emit selectionChanged();
    emit draftChanged();
    emit dirtyChanged();
}

void Backend::refresh() {
    if (m_state != QStringLiteral("ready") || m_refreshing || m_demo || m_emptyingTrash)
        return;
    if (!m_api->isConfigured()) {
        setError(tr("The server isn't configured."));
        return;
    }
    m_refreshing = true;
    setError(QString());
    m_api->requestNotes();
}

void Backend::setSearch(const QString &text) {
    if (m_search == text)
        return;
    m_search = text;
    emit searchChanged();
    emit notesChanged();
}

void Backend::setFilter(const QString &filter) {
    if (filter != QStringLiteral("notes") && filter != QStringLiteral("archive")
        && filter != QStringLiteral("trash"))
        return;
    if (m_filter == filter)
        return;
    m_filter = filter;
    emit filterChanged();
    emit notesChanged();
}

void Backend::selectNote(const QString &id) {
    if (id == m_selectedId)
        return;
    if (m_dirty) {
        setError(tr("Save or discard your changes before opening another note."));
        return;
    }

    removeEmptyNewNote();
    const auto it = m_notes.constFind(id);
    if (it == m_notes.constEnd())
        return;

    m_selectedId = id;
    loadDraft(*it);
    emit selectionChanged();
    emit notesChanged();
}

void Backend::newNote() {
    if (m_state != QStringLiteral("ready") && !m_demo)
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't create notes."));
        return;
    }
    if (m_dirty)
        return;

    removeEmptyNewNote();

    Note note;
    note.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    note.color = QStringLiteral("default");
    note.position = nowMs();
    note.createdAt = nowMs();
    note.updatedAt = nowMs();
    m_notes.insert(note.id, note);
    setNewNote(true);
    m_selectedId = note.id;
    loadDraft(note);
    if (m_filter != QStringLiteral("notes"))
        setFilter(QStringLiteral("notes"));
    emit selectionChanged();
    emit notesChanged();
}

void Backend::saveDraft() {
    m_pendingSelect.clear();
    saveNow();
}

void Backend::saveDraftThenSelect(const QString &id) {
    m_pendingSelect = id;
    if (!m_dirty) {
        m_pendingSelect.clear();
        selectNote(id);
        return;
    }
    saveNow();
}

void Backend::saveNow(bool explicitSave) {
    if ((m_state != QStringLiteral("ready") && !m_demo) || m_saving || !hasSelection())
        return;
    if (!m_dirty) {
        if (!m_pendingSelect.isEmpty()) {
            const QString id = m_pendingSelect;
            m_pendingSelect.clear();
            selectNote(id);
        }
        return;
    }
    if (!m_canWrite) {
        m_pendingSelect.clear();
        setError(tr("This token is read-only, so it can't save notes."));
        return;
    }
    if (m_offline && !m_demo) {
        // Pin, archive and trash can still change the draft offline; only an
        // explicit Save asks for the passphrase and a reconnect.
        if (!explicitSave) {
            setNotice(tr("Offline. This change will be saved when you reconnect."));
            return;
        }
        requireReconnect(tr("You're offline. Enter your passphrase to reconnect and save your note."));
        return;
    }

    if (m_demo) {
        const auto it = m_notes.find(m_selectedId);
        if (it != m_notes.end())
            m_base = *it;
        setDirty(false);
        setNotice(tr("Saved"));
        if (!m_pendingSelect.isEmpty()) {
            const QString id = m_pendingSelect;
            m_pendingSelect.clear();
            selectNote(id);
        }
        return;
    }

    m_recreated = false;
    sendDraft(m_newNote ? 0 : m_base.version);
}

void Backend::sendDraft(int baseVersion) {
    const auto it = m_notes.constFind(m_selectedId);
    if (it == m_notes.constEnd())
        return;

    const Note &note = *it;
    QJsonObject plaintext;
    plaintext.insert("title", note.title);
    plaintext.insert("body", note.body);
    plaintext.insert("color", note.color);
    plaintext.insert("labels", QJsonArray::fromStringList(note.labels));

    QString ciphertext, iv, error;
    if (!Crypto::encryptNote(m_dek, note.id, plaintext, ciphertext, iv, error)) {
        setError(error);
        return;
    }

    QJsonObject body;
    body.insert("ciphertext", ciphertext);
    body.insert("iv", iv);
    body.insert("pinned", note.pinned);
    body.insert("archived", note.archived);
    body.insert("trashedAt", note.trashedAt > 0 ? QJsonValue(double(note.trashedAt)) : QJsonValue());
    body.insert("position", double(note.position > 0 ? note.position : nowMs()));
    body.insert("baseVersion", baseVersion);

    m_savingId = note.id;
    m_savingSnapshot = note;
    m_savingBaseVersion = baseVersion;
    setSaving(true);
    setError(QString());

    m_api->putNote(note.id, body);
}

void Backend::finishSaved(const QString &id, const QJsonObject &serverNote) {
    const Note draft = m_notes.value(id);
    Note stored;
    Note meta = fromServer(serverNote);

    if (!meta.ciphertext.isEmpty() && decrypt(meta)) {
        stored = meta;
    } else {
        stored = m_savingSnapshot;
        stored.version = meta.version;
        stored.updatedAt = meta.updatedAt;
        stored.createdAt = meta.createdAt;
        stored.position = meta.position;
        stored.trashedAt = meta.trashedAt;
        stored.pinned = meta.pinned;
        stored.archived = meta.archived;
        stored.id = id;
    }
    if (stored.version <= 0)
        stored.version = m_savingBaseVersion + 1;
    if (stored.updatedAt <= 0)
        stored.updatedAt = nowMs();
    if (stored.position <= 0)
        stored.position = m_savingSnapshot.position;

    const bool sameAsSent = draft.title == m_savingSnapshot.title && draft.body == m_savingSnapshot.body
        && draft.labels == m_savingSnapshot.labels && draft.color == m_savingSnapshot.color
        && draft.pinned == m_savingSnapshot.pinned && draft.archived == m_savingSnapshot.archived
        && draft.trashedAt == m_savingSnapshot.trashedAt;

    if (id == m_selectedId) {
        if (sameAsSent) {
            m_notes[id] = stored;
            m_base = stored;
            setDirty(false);
        } else {
            // Typed while the save was in flight: keep the newer text and use
            // the version the server now has.
            Note keep = draft;
            keep.version = stored.version;
            keep.createdAt = stored.createdAt;
            keep.updatedAt = stored.updatedAt;
            keep.position = stored.position;
            m_notes[id] = keep;
            m_base = stored;
            setDirty(keep.title != m_base.title || keep.body != m_base.body || keep.labels != m_base.labels
                     || keep.color != m_base.color || keep.pinned != m_base.pinned
                     || keep.archived != m_base.archived || keep.trashedAt != m_base.trashedAt);
            if (keep.title != stored.title || keep.body != stored.body) {
                ++m_revision;
                emit draftRevisionChanged();
            }
        }
        setNewNote(false);
    } else {
        m_notes[id] = stored;
    }

    m_savingId.clear();
    setSaving(false);
    setOffline(false);
    setTokenRejected(false);
    m_retriedSave = 0;
    m_recreated = false;
    setError(QString());
    setNotice(m_mergedSave ? tr("Merged changes from another device and saved.") : tr("Saved"));
    m_mergedSave = false;

    emit draftChanged();
    emit notesChanged();
    ensureSelectionInFilter();

    if (!m_pendingSelect.isEmpty()) {
        const QString next = m_pendingSelect;
        m_pendingSelect.clear();
        selectNote(next);
    }
}

void Backend::onSaveConflict(const QString &id, const QJsonObject &current) {
    if (id != m_savingId)
        return;

    Note theirs = fromServer(current);
    if (!theirs.ciphertext.isEmpty() && !decrypt(theirs)) {
        setSaving(false);
        m_savingId.clear();
        setError(tr("This note changed elsewhere, and its new content couldn't be decrypted."));
        return;
    }
    theirs.id = id;

    const Note mine = m_notes.value(id);
    if (m_retriedSave >= 1) {
        // A second conflict in a row: let the user decide.
        setSaving(false);
        m_savingId.clear();
        showConflict(mine, theirs);
        return;
    }

    m_retriedSave = 1;
    if (!mergeRemote(theirs)) {
        setSaving(false);
        m_savingId.clear();
        showConflict(mine, theirs);
    }
}

bool Backend::mergeRemote(const Note &theirs) {
    const Note mine = m_notes.value(m_selectedId);
    QString body;
    if (!Merge::text(m_base.body, mine.body, theirs.body, body))
        return false;

    Note merged = mine;
    merged.title = mine.title != m_base.title ? mine.title : theirs.title;
    merged.body = body;
    merged.color = mine.color != m_base.color ? mine.color : theirs.color;
    merged.labels = unionLabels(mine.labels, theirs.labels);
    merged.trashedAt = theirs.trashedAt;
    merged.version = theirs.version;
    merged.createdAt = theirs.createdAt;
    merged.updatedAt = theirs.updatedAt;
    merged.position = theirs.position;

    m_notes[m_selectedId] = merged;
    m_base = merged;
    m_labelsText = merged.labels.join(QStringLiteral(", "));
    setDirty(true);
    m_mergedSave = true;
    ++m_revision;
    emit draftRevisionChanged();
    emit draftChanged();
    emit notesChanged();

    sendDraft(theirs.version);
    return true;
}

void Backend::showConflict(const Note &mine, const Note &theirs) {
    m_conflictMine = mine;
    m_conflictTheirs = theirs;
    emit conflictRaised(mine.title, mine.body, theirs.title, theirs.body);
}

void Backend::resolveConflict(const QString &choice) {
    if (m_conflictTheirs.id.isEmpty() || m_conflictTheirs.id != m_selectedId)
        return;

    const Note theirs = m_conflictTheirs;
    const Note mine = m_conflictMine;
    m_conflictMine = Note{};
    m_conflictTheirs = Note{};

    if (choice == QStringLiteral("theirs")) {
        m_notes[m_selectedId] = theirs;
        m_base = theirs;
        m_labelsText = theirs.labels.join(QStringLiteral(", "));
        setDirty(false);
        setNewNote(false);
        ++m_revision;
        emit draftRevisionChanged();
        emit draftChanged();
        emit notesChanged();
        setNotice(tr("Kept the version from the server."));
        ensureSelectionInFilter();
        return;
    }

    Note content = mine;
    if (choice == QStringLiteral("both")) {
        content.body = mine.body;
        if (!theirs.body.isEmpty()) {
            if (!content.body.isEmpty() && !content.body.endsWith(QLatin1Char('\n')))
                content.body.append(QLatin1Char('\n'));
            content.body.append(QLatin1Char('\n')).append(theirs.body);
        }
        if (content.title.isEmpty())
            content.title = theirs.title;
        content.labels = unionLabels(mine.labels, theirs.labels);
        m_mergedSave = true;
        ++m_revision;
        emit draftRevisionChanged();
    }

    content.id = theirs.id;
    content.version = theirs.version;
    content.createdAt = theirs.createdAt;
    content.updatedAt = theirs.updatedAt;
    content.position = theirs.position;
    content.trashedAt = theirs.trashedAt;
    m_notes[m_selectedId] = content;
    m_base = theirs;
    m_labelsText = content.labels.join(QStringLiteral(", "));
    setDirty(true);
    m_retriedSave = 1;
    emit draftChanged();
    emit notesChanged();

    sendDraft(theirs.version);
}

void Backend::onSaveFailed(const QString &id, const QString &message, int status) {
    if (id != m_savingId)
        return;

    const bool deletedRemotely = status == 404 && !m_newNote && m_savingBaseVersion > 0;
    if (deletedRemotely && !m_recreated) {
        // The note was deleted on another device while it was open here. The
        // user's edit wins: write it back as a new note.
        m_recreated = true;
        m_retriedSave = 0;
        setSaving(false);
        Note &draft = m_notes[m_selectedId];
        draft.version = 0;
        draft.position = nowMs();
        m_base = Note{};
        m_base.id = draft.id;
        setError(QString());
        setNotice(tr("This note was deleted on another device. Saving your copy as a new note."));
        sendDraft(0);
        return;
    }

    setSaving(false);
    m_savingId.clear();
    if (isConnectionFailure(status) || status == 401) {
        // The save never reached the server, or the session expired. Keep the
        // draft, ask for the passphrase again, and retry after reconnecting.
        setOffline(isConnectionFailure(status));
        setTokenRejected(status == 401);
        requireReconnect(message);
        return;
    }
    m_pendingSelect.clear();
    setError(message);
}

void Backend::discardDraft() {
    if (!hasSelection())
        return;

    if (m_newNote) {
        m_notes.remove(m_selectedId);
        setNewNote(false);
        clearSelection();
        selectFirstVisible();
        emit notesChanged();
        return;
    }

    const auto it = m_notes.find(m_selectedId);
    if (it != m_notes.end())
        *it = m_base;
    m_labelsText = m_base.labels.join(QStringLiteral(", "));
    setDirty(false);
    ++m_revision;
    emit draftRevisionChanged();
    emit draftChanged();
    emit notesChanged();
}

void Backend::setDraftTitle(const QString &text) {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end() || it->title == text)
        return;
    it->title = text;
    setDirty(it->title != m_base.title || it->body != m_base.body || it->labels != m_base.labels
             || it->color != m_base.color || it->pinned != m_base.pinned
             || it->archived != m_base.archived || it->trashedAt != m_base.trashedAt);
    emit draftChanged();
    emit notesChanged();
}

void Backend::setDraftBody(const QString &text) {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end() || it->body == text)
        return;
    it->body = text;
    setDirty(it->title != m_base.title || it->body != m_base.body || it->labels != m_base.labels
             || it->color != m_base.color || it->pinned != m_base.pinned
             || it->archived != m_base.archived || it->trashedAt != m_base.trashedAt);
    emit draftChanged();
    requestAttachmentPreviews();
}

void Backend::setDraftLabels(const QString &text) {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end() || m_labelsText == text)
        return;

    m_labelsText = text;
    QStringList labels;
    for (const QString &part : text.split(QLatin1Char(','))) {
        const QString label = part.trimmed();
        if (!label.isEmpty() && !labels.contains(label))
            labels.append(label);
    }
    it->labels = labels;
    setDirty(it->title != m_base.title || it->body != m_base.body || it->labels != m_base.labels
             || it->color != m_base.color || it->pinned != m_base.pinned
             || it->archived != m_base.archived || it->trashedAt != m_base.trashedAt);
    emit draftChanged();
    emit notesChanged();
}

void Backend::setDraftColor(const QString &color) {
    if (!kColors.contains(color))
        return;
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end() || it->color == color)
        return;
    it->color = color;
    setDirty(it->title != m_base.title || it->body != m_base.body || it->labels != m_base.labels
             || it->color != m_base.color || it->pinned != m_base.pinned
             || it->archived != m_base.archived || it->trashedAt != m_base.trashedAt);
    emit draftChanged();
    emit notesChanged();
}

void Backend::togglePinned() {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end())
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't change notes."));
        return;
    }
    it->pinned = !it->pinned;
    setDirty(true);
    emit draftChanged();
    emit notesChanged();
    saveNow(false);
}

void Backend::toggleArchived() {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end())
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't change notes."));
        return;
    }
    it->archived = !it->archived;
    setDirty(true);
    emit draftChanged();
    emit notesChanged();
    saveNow(false);
}

void Backend::trashSelected() {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end())
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't change notes."));
        return;
    }
    it->trashedAt = nowMs();
    setDirty(true);
    emit draftChanged();
    saveNow(false);
}

void Backend::restoreSelected() {
    const auto it = m_notes.find(m_selectedId);
    if (it == m_notes.end())
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't change notes."));
        return;
    }
    it->trashedAt = 0;
    setDirty(true);
    emit draftChanged();
    saveNow(false);
}

void Backend::deleteSelected() {
    if (!hasSelection() || m_saving)
        return;
    const Note note = m_notes.value(m_selectedId);
    if (note.trashedAt <= 0) {
        setError(tr("Move this note to the trash before deleting it forever."));
        return;
    }
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't delete notes."));
        return;
    }

    m_savingId = note.id;
    setSaving(true);
    setError(QString());
    m_api->deleteNote(note.id);
}

void Backend::emptyTrash() {
    if (m_state != QStringLiteral("ready") || m_saving || m_emptyingTrash)
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't delete notes."));
        return;
    }

    QStringList ids;
    for (auto it = m_notes.constBegin(); it != m_notes.constEnd(); ++it)
        if (it->trashedAt > 0)
            ids.append(it.key());
    if (ids.isEmpty())
        return;

    if (m_demo) {
        for (const QString &id : ids) {
            m_deletedIds.insert(id);
            m_notes.remove(id);
            if (m_selectedId == id)
                clearSelection();
        }
        emit notesChanged();
        setNotice(tr("Trash emptied"));
        return;
    }

    // The API deletes one note per request; the replies drive the queue so a
    // slow server never has several permanent deletes in flight at once.
    m_emptyingTrash = true;
    m_emptyTrashQueue = ids;
    setError(QString());
    deleteNextTrashed();
}

void Backend::deleteNextTrashed() {
    while (!m_emptyTrashQueue.isEmpty()) {
        const QString id = m_emptyTrashQueue.takeFirst();
        if (!m_notes.contains(id))
            continue;
        m_savingId = id;
        setSaving(true);
        m_api->deleteNote(id);
        return;
    }

    m_emptyingTrash = false;
    setSaving(false);
    m_savingId.clear();
    emit notesChanged();
    setNotice(tr("Trash emptied"));
    if (m_selectedId.isEmpty())
        selectFirstVisible();
}

// A share link holds a sealed snapshot; nothing readable leaves the machine
// and the key stays in the link's fragment. NoteFlare only lets the web app
// create one, so a token is refused with a readable explanation.
void Backend::shareSelected() {
    if (!hasSelection())
        return;
    if (!selectedReadable()) {
        setError(tr("This note can't be shared because it couldn't be decrypted."));
        return;
    }
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't share notes."));
        return;
    }
    if (draftTrashed()) {
        setError(tr("Restore this note before sharing it."));
        return;
    }
    if (m_newNote) {
        setError(tr("Save this note before sharing it."));
        return;
    }

    Crypto::SealedShare share;
    QString error;
    if (!Crypto::sealShare(draftTitle(), draftBody(), share, error)) {
        setError(error);
        return;
    }

    m_shareId = share.id;
    m_shareKey = share.key;
    setError(QString());

    // Seven days, the web app's default. The server decides whether a token
    // may create links at all.
    const QJsonObject body{{"id", share.id},
                           {"noteId", m_selectedId},
                           {"ciphertext", share.ciphertext},
                           {"iv", share.iv},
                           {"days", 7}};
    m_api->createShare(body);
}

void Backend::onShareCreated(const QString &id) {
    if (id != m_shareId || m_shareKey.isEmpty())
        return;
    const QString url = m_url + QStringLiteral("/s/") + id + QLatin1Char('#') + m_shareKey;
    m_shareId.clear();
    m_shareKey.clear();
    QGuiApplication::clipboard()->setText(url);
    setNotice(tr("Share link copied to the clipboard."));
    emit shareReady(url);
}

void Backend::onShareFailed(const QString &message) {
    m_shareId.clear();
    m_shareKey.clear();
    emit shareUnavailable(message);
}

void Backend::attachFile(const QUrl &file) {
    if (m_state != QStringLiteral("ready"))
        return;
    if (!m_canWrite) {
        setError(tr("This token is read-only, so it can't change notes."));
        return;
    }
    if (!m_attachments) {
        setError(tr("This server doesn't store attachments."));
        return;
    }
    if (!file.isLocalFile()) {
        setError(tr("That file couldn't be read."));
        return;
    }

    const QFileInfo info(file.toLocalFile());
    if (!info.isFile() || !info.isReadable()) {
        setError(tr("That file couldn't be read."));
        return;
    }
    if (info.size() > kMaxAttachmentBytes) {
        setError(tr("That file is too large to attach (10 MB at most)."));
        return;
    }

    QFile input(info.absoluteFilePath());
    if (!input.open(QIODevice::ReadOnly)) {
        setError(tr("That file couldn't be read: %1").arg(input.errorString()));
        return;
    }
    const QByteArray bytes = input.readAll();
    input.close();

    const QString name = info.fileName();
    const QString imageType = imageTypeForSuffix(info.suffix());
    QString type = imageType;
    if (type.isEmpty()) {
        type = QMimeDatabase().mimeTypeForFile(info).name();
        if (type.isEmpty())
            type = QStringLiteral("application/octet-stream");
    }

    // Images show inline; every other file becomes a link with its size, the
    // same Markdown NoteFlare's web app writes.
    const QString label = imageType.isEmpty()
        ? attachmentLabel(QStringLiteral("%1 (%2)").arg(name, formatSize(bytes.size())),
                          QStringLiteral("file"))
        : attachmentLabel(info.completeBaseName(), QStringLiteral("image"));

    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QByteArray blob;
    QString error;
    if (!Crypto::encryptBlob(m_dek, id, bytes, type, imageType.isEmpty() ? name : QString(),
                             blob, error)) {
        setError(error);
        return;
    }

    const QString markdown = imageType.isEmpty()
        ? QStringLiteral("[%1](/api/blobs/%2)").arg(label, id)
        : QStringLiteral("![%1](/api/blobs/%2)").arg(label, id);

    // The bytes in hand are the image itself, so the preview needs no download.
    if (!imageType.isEmpty()) {
        QImage image;
        if (image.loadFromData(bytes)) {
            if (image.width() > kMaxPreviewWidth)
                image = image.scaledToWidth(kMaxPreviewWidth, Qt::SmoothTransformation);
            m_images.insert(id, image);
        }
    }

    m_uploads.insert(id, PendingAttachment{markdown, name, m_selectedId});
    setError(QString());
    setNotice(tr("Attaching %1…").arg(name));
    m_api->uploadBlob(id, blob);
}

void Backend::onBlobUploaded(const QString &id) {
    const auto it = m_uploads.find(id);
    if (it == m_uploads.end())
        return;
    const PendingAttachment pending = *it;
    m_uploads.erase(it);
    if (pending.noteId != m_selectedId) {
        setError(tr("The attachment was uploaded, but another note opened first. Attach it again."));
        return;
    }
    emit attachmentUploaded(pending.markdown);
    if (m_images.contains(id)) {
        ++m_attachmentRevision;
        emit attachmentRevisionChanged();
    }
    setNotice(tr("Attached %1").arg(pending.name));
}

void Backend::onBlobUploadFailed(const QString &id, const QString &message) {
    const auto it = m_uploads.find(id);
    if (it == m_uploads.end())
        return;
    const QString name = it->name;
    m_uploads.erase(it);
    if (m_images.remove(id) > 0) {
        ++m_attachmentRevision;
        emit attachmentRevisionChanged();
    }
    setError(tr("Couldn't attach %1: %2").arg(name, message));
}

void Backend::onBlobDownloaded(const QString &id, const QByteArray &data) {
    m_imageRequests.remove(id);
    if (m_dek.isEmpty() || m_images.contains(id))
        return;

    QByteArray bytes;
    QString type, name, error;
    if (!Crypto::decryptBlob(m_dek, id, data, bytes, type, name, error))
        return;
    QImage image;
    if (!image.loadFromData(bytes))
        return;
    if (image.width() > kMaxPreviewWidth)
        image = image.scaledToWidth(kMaxPreviewWidth, Qt::SmoothTransformation);
    m_images.insert(id, image);
    ++m_attachmentRevision;
    emit attachmentRevisionChanged();
}

void Backend::requestAttachmentPreviews() {
    if (m_dek.isEmpty())
        return;
    auto matches = attachmentImageReference().globalMatch(draftBody());
    while (matches.hasNext()) {
        const QString id = matches.next().captured(3).toLower();
        if (m_images.contains(id) || m_imageRequests.contains(id))
            continue;
        m_imageRequests.insert(id);
        m_api->downloadBlob(id);
    }
}

void Backend::clearAttachmentCache() {
    m_uploads.clear();
    m_images.clear();
    m_imageRequests.clear();
    ++m_attachmentRevision;
    emit attachmentRevisionChanged();
}

QImage Backend::attachmentImage(const QString &id) const {
    const QString key = id.section(QLatin1Char('?'), 0, 0).toLower();
    return m_images.value(key);
}

QString Backend::renderMarkdown(const QString &markdown, const QString &linkColor) const {
    // Decrypted images are served through image://noteflare/<id>. Anything not
    // fetched yet becomes a plain link, so the preview never shows a broken
    // image or an empty gap.
    QString rewritten;
    int last = 0;
    auto matches = attachmentImageReference().globalMatch(markdown);
    while (matches.hasNext()) {
        const auto match = matches.next();
        rewritten += markdown.mid(last, match.capturedStart() - last);
        const QString id = match.captured(3).toLower();
        if (m_images.contains(id)) {
            rewritten += QStringLiteral("![%1](image://noteflare/%2?v=%3)")
                             .arg(match.captured(1), id)
                             .arg(m_attachmentRevision);
        } else {
            const QString label = match.captured(1).isEmpty()
                ? QStringLiteral("image") : match.captured(1);
            rewritten += QStringLiteral("[%1](%2)").arg(label, match.captured(2));
        }
        last = match.capturedEnd();
    }
    rewritten += markdown.mid(last);
    return Markdown::render(rewritten, linkColor);
}

void Backend::loadDraft(const Note &note) {
    m_base = note;
    if (const auto it = m_notes.find(note.id); it != m_notes.end())
        *it = note;
    m_labelsText = note.labels.join(QStringLiteral(", "));
    setDirty(false);
    ++m_revision;
    emit draftRevisionChanged();
    emit draftChanged();
    requestAttachmentPreviews();
}

void Backend::clearSelection() {
    if (m_selectedId.isEmpty())
        return;
    m_selectedId.clear();
    m_base = Note{};
    m_labelsText.clear();
    setNewNote(false);
    setDirty(false);
    ++m_revision;
    emit draftRevisionChanged();
    emit draftChanged();
    emit selectionChanged();
}

void Backend::removeEmptyNewNote() {
    if (m_newNote && !m_selectedId.isEmpty() && !m_dirty) {
        m_notes.remove(m_selectedId);
        setNewNote(false);
        m_selectedId.clear();
        m_base = Note{};
        m_labelsText.clear();
        ++m_revision;
        emit draftRevisionChanged();
        emit draftChanged();
        emit selectionChanged();
        emit notesChanged();
    }
}

void Backend::selectFirstVisible() {
    const QStringList ids = visibleIds();
    if (ids.isEmpty())
        return;
    m_selectedId = ids.first();
    loadDraft(m_notes.value(m_selectedId));
    emit selectionChanged();
    emit notesChanged();
}

void Backend::ensureSelectionInFilter() {
    if (m_selectedId.isEmpty())
        return;
    const auto it = m_notes.constFind(m_selectedId);
    if (it == m_notes.constEnd()) {
        clearSelection();
        selectFirstVisible();
        return;
    }
    if (!matchesFilter(*it) && !m_dirty) {
        clearSelection();
        selectFirstVisible();
    }
}

// QML opens a note in preview unless it is a new note that still needs a
// title and a body.
void Backend::setNewNote(bool value) {
    if (m_newNote == value)
        return;
    m_newNote = value;
    emit draftNewChanged();
}

Backend::Note Backend::fromServer(const QJsonObject &object) const {
    Note note;
    note.id = object.value("id").toString();
    note.ciphertext = object.value("ciphertext").toString();
    note.iv = object.value("iv").toString();
    note.pinned = object.value("pinned").toBool();
    note.archived = object.value("archived").toBool();
    note.trashedAt = qint64(object.value("trashedAt").toDouble());
    note.position = qint64(object.value("position").toDouble());
    note.version = object.value("version").toInt();
    note.createdAt = qint64(object.value("createdAt").toDouble());
    note.updatedAt = qint64(object.value("updatedAt").toDouble());
    note.decrypted = false;
    return note;
}

bool Backend::decrypt(Note &note) const {
    QJsonObject plaintext;
    QString error;
    if (!Crypto::decryptNote(m_dek, note.id, note.ciphertext, note.iv, plaintext, error))
        return false;

    note.title = plaintext.value("title").toString();
    note.body = plaintext.value("body").toString();
    note.color = plaintext.value("color").toString();
    if (!kColors.contains(note.color))
        note.color = QStringLiteral("default");
    note.labels.clear();
    for (const QJsonValue &label : plaintext.value("labels").toArray()) {
        const QString text = label.toString();
        if (!text.isEmpty() && !note.labels.contains(text))
            note.labels.append(text);
    }
    note.decrypted = true;
    return true;
}

QVariantMap Backend::row(const Note &note) const {
    QVariantList labels;
    for (const QString &label : note.labels)
        labels.append(label);

    QVariantMap map;
    map.insert("id", note.id);
    map.insert("title", note.title.isEmpty() ? tr("Untitled") : note.title);
    map.insert("excerpt", excerpt(note.body));
    map.insert("labels", labels);
    map.insert("color", note.color);
    map.insert("pinned", note.pinned);
    map.insert("archived", note.archived);
    map.insert("trashed", note.trashedAt > 0);
    map.insert("updatedAt", double(note.updatedAt));
    return map;
}

QStringList Backend::visibleIds() const {
    QStringList ids;
    for (auto it = m_notes.constBegin(); it != m_notes.constEnd(); ++it)
        if (matchesFilter(it.value()) && matchesSearch(it.value()))
            ids.append(it.key());

    std::sort(ids.begin(), ids.end(), [this](const QString &left, const QString &right) {
        const Note &a = m_notes[left];
        const Note &b = m_notes[right];
        if (a.pinned != b.pinned)
            return a.pinned;
        if (a.position != b.position)
            return a.position > b.position;
        return a.updatedAt > b.updatedAt;
    });
    return ids;
}

bool Backend::matchesFilter(const Note &note) const {
    if (note.trashedAt > 0)
        return m_filter == QStringLiteral("trash");
    if (m_filter == QStringLiteral("archive"))
        return note.archived;
    if (m_filter == QStringLiteral("trash"))
        return false;
    return !note.archived;
}

bool Backend::matchesSearch(const Note &note) const {
    if (m_search.isEmpty())
        return true;
    const QString needle = m_search.trimmed();
    if (needle.isEmpty())
        return true;
    if (note.title.contains(needle, Qt::CaseInsensitive)
        || note.body.contains(needle, Qt::CaseInsensitive))
        return true;
    for (const QString &label : note.labels)
        if (label.contains(needle, Qt::CaseInsensitive))
            return true;
    return false;
}

QString Backend::excerpt(const QString &body) const {
    // The board and the list show the opening words, without the Markdown that
    // gives them structure. A few lines are enough to fill a bento tile and to
    // let its height follow how much the note has to say.
    static const QRegularExpression leading(
        QStringLiteral("^(?:#{1,6}\\s+|>\\s*|[-*+]\\s+|\\d+\\.\\s+|\\[[ xX]\\]\\s*)+"));
    static const QRegularExpression emphasis(QStringLiteral("[*_`]"));
    static const QRegularExpression image(QStringLiteral("!\\[[^\\]]*\\]\\([^)]*\\)"));
    static const QRegularExpression link(QStringLiteral("\\[([^\\]]*)\\]\\([^)]*\\)"));

    QStringList parts;
    QString text;
    for (QString line : body.split(QLatin1Char('\n'))) {
        line = line.trimmed();
        line.remove(leading);
        line.remove(image);
        line.replace(link, QStringLiteral("\\1"));
        line.remove(emphasis);
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        parts << line;
        text = parts.join(QStringLiteral(" · "));
        if (text.size() >= 160)
            break;
    }
    return text.left(180);
}

void Backend::seedDemo() {
    m_demo = true;
    m_state = QStringLiteral("ready");
    m_account = QStringLiteral("you@example.com");
    m_canWrite = true;
    m_attachments = true;
    m_url = QStringLiteral("https://notes.example.com");
    m_dek = QByteArray(32, '\0');
    m_lastSync = nowMs();

    auto add = [this](const QString &id, const QString &title, const QString &body,
                      const QStringList &labels, const QString &color, bool pinned, qint64 offset) {
        Note note;
        note.id = id;
        note.title = title;
        note.body = body;
        note.labels = labels;
        note.color = color;
        note.pinned = pinned;
        note.position = nowMs() - offset;
        note.createdAt = note.position;
        note.updatedAt = note.position;
        note.version = 3;
        m_notes.insert(id, note);
    };

    add(QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1001"),
        QStringLiteral("Groceries"),
        QStringLiteral("- [ ] milk\n- [ ] eggs\n- [x] coffee\n- [ ] bread\n\nPick up the good bread from the corner bakery."),
        {QStringLiteral("home")}, QStringLiteral("sage"), true, 120000);
    add(QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1002"),
        QStringLiteral("Trip to Đà Lạt"),
        QStringLiteral("## Before we go\n\n- [ ] Book flights\n- [ ] Pack a jacket\n- [ ] Download the map\n\n> The night market is worth a second visit.\n\nRemember to bring the camera."),
        {QStringLiteral("travel"), QStringLiteral("summer")}, QStringLiteral("sky"), false, 900000);
    add(QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1003"),
        QStringLiteral("Reading list"),
        QStringLiteral("1. *The Left Hand of Darkness*\n2. *Piranesi*\n3. *A Psalm for the Wild-Built*\n\nAsk Mia what she thought of the ending."),
        {QStringLiteral("books")}, QStringLiteral("lilac"), false, 3600000);
    add(QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1004"),
        QStringLiteral("Home server"),
        QStringLiteral("Backups run at 03:00.\n\n- [x] Move the photo library\n- [ ] Rotate the SSH keys\n- [ ] Replace the noisy fan"),
        {QStringLiteral("home"), QStringLiteral("tech")}, QStringLiteral("clay"), false, 7200000);

    // A made-up attachment, so the harness can exercise decrypted image
    // previews without a server. Real notes get theirs from the vault.
    const QString photoId = QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d2001");
    QImage photo(480, 270, QImage::Format_ARGB32);
    photo.fill(QColor("#243447"));
    {
        QPainter painter(&photo);
        QLinearGradient sky(0, 0, 0, photo.height());
        sky.setColorAt(0.0, QColor("#243447"));
        sky.setColorAt(0.55, QColor("#6f8a9a"));
        sky.setColorAt(0.56, QColor("#2f4a3f"));
        sky.setColorAt(1.0, QColor("#1d2f2a"));
        painter.fillRect(photo.rect(), sky);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#f2d9a0"));
        painter.drawEllipse(QPointF(360, 84), 24, 24);
        QPainterPath hills;
        hills.moveTo(0, 190);
        hills.lineTo(120, 120);
        hills.lineTo(250, 195);
        hills.lineTo(360, 140);
        hills.lineTo(480, 205);
        hills.lineTo(480, 270);
        hills.lineTo(0, 270);
        hills.closeSubpath();
        painter.setBrush(QColor("#16241f"));
        painter.drawPath(hills);
    }
    m_images.insert(photoId, photo);
    m_notes[QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1002")].body +=
        QStringLiteral("\n\n![Đà Lạt at dusk](/api/blobs/%1)").arg(photoId);
    ++m_attachmentRevision;
    emit attachmentRevisionChanged();

    m_selectedId = QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1001");
    loadDraft(m_notes.value(m_selectedId));
    setState(QStringLiteral("ready"));
    emit accountChanged();
    emit canWriteChanged();
    emit serverChanged();
    emit lastSyncChanged();
    emit notesChanged();
    emit selectionChanged();
}
