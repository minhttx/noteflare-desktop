#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

class QNetworkReply;

// The NoteFlare HTTP API: tokens in, ciphertext out. It never sees a
// passphrase or a decrypted note.
class Api : public QObject {
    Q_OBJECT
public:
    explicit Api(QObject *parent = nullptr);

    // Accepts "notes.example.com", "https://notes.example.com/api/v1/" and the
    // like, and returns the server root without the API path.
    static QString normalizeUrl(const QString &input);

    // Joins an API base with an endpoint path. Queries are kept out of the
    // path because QUrl::setPath() would escape the '?'.
    static QUrl requestUrl(const QUrl &base, const QString &path);

    void setEndpoint(const QString &root);
    QString endpoint() const { return m_endpoint; }
    void setToken(const QString &token);
    bool isConfigured() const;

    void requestMe();
    void requestVault();
    void requestNotes();
    void putNote(const QString &id, const QJsonObject &body);
    void deleteNote(const QString &id);
    void uploadBlob(const QString &id, const QByteArray &body);
    void downloadBlob(const QString &id);
    void createShare(const QJsonObject &body);

    // The message shown for an HTTP failure, in the user's language.
    static QString describeFailure(int status, const QString &code, const QString &fallback);

signals:
    void meReceived(const QJsonObject &me);
    void vaultReceived(const QJsonObject &vault);
    void notesReceived(const QJsonArray &notes);
    void saved(const QString &id, const QJsonObject &note);
    void saveConflict(const QString &id, const QJsonObject &current);
    void saveFailed(const QString &id, const QString &message, int status);
    void removed(const QString &id);
    void blobUploaded(const QString &id);
    void blobUploadFailed(const QString &id, const QString &message, int status);
    void blobDownloaded(const QString &id, const QByteArray &data);
    void blobDownloadFailed(const QString &id);
    void shareCreated(const QString &id);
    void shareFailed(const QString &id, const QString &message, int status);
    void failed(const QString &message, int status);

private:
    enum Operation { Me, Vault, Notes, Save, Remove, BlobUpload, BlobDownload, Share };

    QNetworkReply *send(const QByteArray &verb, const QString &path, const QByteArray &body = {},
                        const QByteArray &contentType = {}, int transferTimeout = 0);
    void finish(QNetworkReply *reply);

    QNetworkAccessManager m_manager;
    QUrl m_base;
    QString m_endpoint;
    QString m_token;
};
