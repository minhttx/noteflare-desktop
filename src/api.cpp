#include "api.h"

#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

Api::Api(QObject *parent) : QObject(parent) {
    // A server that stops answering must not leave a spinner forever.
    m_manager.setTransferTimeout(30000);
}

QString Api::normalizeUrl(const QString &input) {
    QString text = input.trimmed();
    if (text.isEmpty())
        return {};
    if (!text.contains(QStringLiteral("://")))
        text.prepend(QStringLiteral("https://"));

    QUrl url(text);
    if (!url.isValid() || url.host().isEmpty()
        || (url.scheme() != QStringLiteral("https") && url.scheme() != QStringLiteral("http"))) {
        return {};
    }

    url.setQuery(QString());
    url.setFragment(QString());
    url.setUserInfo(QString());

    // A pasted API address is accepted too; the requests add the path back.
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/')))
        path.chop(1);
    if (path.endsWith(QStringLiteral("/api/v1")))
        path.chop(7);
    else if (path.endsWith(QStringLiteral("/api")))
        path.chop(4);
    url.setPath(path);

    return url.toString(QUrl::StripTrailingSlash);
}

void Api::setEndpoint(const QString &root) {
    m_endpoint = root;
    m_base = QUrl(root + QStringLiteral("/api/v1"));
}

void Api::setToken(const QString &token) {
    m_token = token.trimmed();
}

bool Api::isConfigured() const {
    return m_base.isValid() && !m_base.host().isEmpty() && !m_token.isEmpty();
}

QUrl Api::requestUrl(const QUrl &base, const QString &path) {
    QUrl url(base);
    const int queryStart = path.indexOf(QLatin1Char('?'));
    url.setPath(base.path() + (queryStart < 0 ? path : path.left(queryStart)));
    if (queryStart >= 0)
        url.setQuery(path.mid(queryStart + 1));
    return url;
}

QNetworkReply *Api::send(const QByteArray &verb, const QString &path, const QByteArray &body,
                        const QByteArray &contentType, int transferTimeout) {
    QNetworkRequest request(requestUrl(m_base, path));
    // A save is the one request the user is waiting on; a black-holed
    // connection must turn into the passphrase prompt quickly, not after the
    // manager's 30-second default.
    if (transferTimeout > 0)
        request.setTransferTimeout(transferTimeout);
    if (!path.startsWith(QStringLiteral("/blobs/")))
        request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    request.setRawHeader("User-Agent", "noteflare/1.0");
    if (!body.isEmpty())
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          contentType.isEmpty() ? QByteArray("application/json") : contentType);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = verb == "GET" ? m_manager.get(request)
        : verb == "PUT"                 ? m_manager.put(request, body)
        : verb == "DELETE"              ? m_manager.deleteResource(request)
                                        : m_manager.post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply] { finish(reply); });
    return reply;
}

void Api::requestMe() {
    QNetworkReply *reply = send("GET", QStringLiteral("/me"));
    reply->setProperty("operation", Me);
}

void Api::requestVault() {
    QNetworkReply *reply = send("GET", QStringLiteral("/vault"));
    reply->setProperty("operation", Vault);
}

// The whole vault in one request. Notes are small and a desktop client wants
// to drop notes deleted elsewhere, which a since cursor would not report.
void Api::requestNotes() {
    QNetworkReply *reply = send("GET", QStringLiteral("/notes?since=0"));
    reply->setProperty("operation", Notes);
}

void Api::putNote(const QString &id, const QJsonObject &body) {
    QNetworkReply *reply =
        send("PUT", QStringLiteral("/notes/%1").arg(id),
             QJsonDocument(body).toJson(QJsonDocument::Compact), {}, 12000);
    reply->setProperty("operation", Save);
    reply->setProperty("noteId", id);
}

void Api::deleteNote(const QString &id) {
    QNetworkReply *reply = send("DELETE", QStringLiteral("/notes/%1").arg(id));
    reply->setProperty("operation", Remove);
    reply->setProperty("noteId", id);
}

// Attachments are opaque ciphertext, so the request carries no JSON at all.
void Api::uploadBlob(const QString &id, const QByteArray &body) {
    QNetworkReply *reply = send("PUT", QStringLiteral("/blobs/%1").arg(id), body,
                                QByteArray("application/octet-stream"));
    reply->setProperty("operation", BlobUpload);
    reply->setProperty("blobId", id);
}

void Api::downloadBlob(const QString &id) {
    QNetworkReply *reply = send("GET", QStringLiteral("/blobs/%1").arg(id));
    reply->setProperty("operation", BlobDownload);
    reply->setProperty("blobId", id);
}

void Api::createShare(const QJsonObject &body) {
    QNetworkReply *reply = send("POST", QStringLiteral("/shares"),
                                QJsonDocument(body).toJson(QJsonDocument::Compact));
    reply->setProperty("operation", Share);
    reply->setProperty("shareId", body.value("id").toString());
}

QString Api::describeFailure(int status, const QString &code, const QString &fallback) {
    switch (status) {
    case 401:
        return tr("The token was rejected. Create a new one in NoteFlare under Account → Integrations.");
    case 403:
        return tr("This token is read-only, so it can't change notes.");
    case 404:
        return tr("That note no longer exists on the server.");
    case 405:
        return tr("The server doesn't allow that request.");
    case 413:
        return tr("That's too large for the server to store.");
    case 415:
        return tr("The server rejected the request format.");
    case 429:
        return tr("The server is asking clients to slow down. Try again in a minute.");
    case 501:
        if (code == QStringLiteral("attachments_disabled"))
            return tr("This server doesn't store attachments.");
        break;
    case 500:
    case 502:
    case 503:
    case 504:
        return tr("The NoteFlare server had a problem. Try again shortly.");
    default:
        break;
    }
    return fallback.isEmpty() ? tr("The server refused the request (HTTP %1).").arg(status) : fallback;
}

void Api::finish(QNetworkReply *reply) {
    reply->deleteLater();

    const Operation operation = Operation(reply->property("operation").toInt());
    const QString id = reply->property("noteId").toString();
    const QString blobId = reply->property("blobId").toString();
    const QString shareId = reply->property("shareId").toString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray raw = reply->readAll();
    // A downloaded attachment is ciphertext, not JSON, and may start with any
    // byte; parsing it would be wasted work and a false redirect warning.
    const QJsonDocument document =
        operation == BlobDownload ? QJsonDocument() : QJsonDocument::fromJson(raw);
    const QJsonObject object = document.object();
    const QString code = object.value("error").toString();

    auto failure = [&](const QString &message) {
        if (operation == Save)
            emit saveFailed(id, message, status);
        else if (operation == BlobUpload)
            emit blobUploadFailed(blobId, message, status);
        else if (operation == BlobDownload)
            emit blobDownloadFailed(blobId);
        else if (operation == Share)
            emit shareFailed(shareId, status == 403
                                              ? tr("Shared links can only be created in the "
                                                   "NoteFlare web app.")
                                              : message,
                             status);
        else
            emit failed(message, status);
    };

    // A transport failure has no HTTP status. A redirect answered with a login
    // page has one, and is caught below.
    if (reply->error() != QNetworkReply::NoError && status == 0) {
        failure(tr("Couldn't reach %1: %2").arg(m_base.host(), reply->errorString()));
        return;
    }

    if (operation != BlobDownload && status >= 200 && status < 300 && document.isNull()
        && raw.trimmed().startsWith('<')) {
        failure(tr("The server answered with a web page instead of the API. Cloudflare Access may still be protecting /api/v1."));
        return;
    }

    if (status == 409 && operation == Save) {
        const QJsonObject current = object.value("current").toObject();
        if (current.isEmpty())
            failure(tr("This note changed on another device, and the server didn't send its copy."));
        else
            emit saveConflict(id, current);
        return;
    }

    if (status < 200 || status >= 300) {
        QString fallback = object.value("message").toString();
        if (fallback.isEmpty() && !code.isEmpty())
            fallback = code;
        failure(describeFailure(status, code, fallback));
        return;
    }

    switch (operation) {
    case Me:
        emit meReceived(object);
        break;
    case Vault:
        emit vaultReceived(object);
        break;
    case Notes:
        emit notesReceived(document.array());
        break;
    case Save:
        emit saved(id, object);
        break;
    case Remove:
        emit removed(id);
        break;
    case BlobUpload:
        emit blobUploaded(blobId);
        break;
    case BlobDownload:
        emit blobDownloaded(blobId, raw);
        break;
    case Share:
        emit shareCreated(object.value("id").toString(shareId));
        break;
    }
}
