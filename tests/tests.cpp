#include <QtTest>

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>

#include <argon2.h>

#include "api.h"
#include "backend.h"
#include "crypto.h"
#include "markdown.h"
#include "merge.h"

class NoteflareTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void noteRoundTrip();
    void ciphertextIsBoundToItsNote();
    void blobRoundTrip();
    void blobCiphertextIsBoundToItsId();
    void shareRoundTrip();
    void shareIsBoundToItsId();
    void hkdfMatchesRfc5869();
    void recoveryCodeIsNormalized();
    void passphraseUnlocksTheVault();
    void wrongPassphraseIsRefused();
    void weakKdfIsRefused();
    void mergeKeepsChangesFromBothSides();
    void mergeRefusesOverlappingLines();
    void mergeAppliesTheSameEditOnce();
    void mergeCombinesInsertionsAtDifferentPlaces();
    void urlIsNormalized();
    void requestUrlKeepsTheQuery();
    void httpFailuresAreExplained();
    void markdownBecomesHtml();
    void markdownLinksFollowTheAccent();
    void hashtagsComeFromVisibleNotes();
    void draftSurvivesLostConnection();
    void draftSurvivesOfflineSave();
    void gatewayErrorAsksForThePassphrase();
    void offlineRefreshKeepsTheEditorOpen();
    void offlineActionsStayLocal();
    void emptyTrashDeletesEveryTrashedNote();
    void rejectedTokenAsksForANewOne();
};

namespace {

const QByteArray kDek = QByteArray::fromHex(
    "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");

QJsonObject vaultWith(const QByteArray &dek, const QString &passphrase) {
    const QByteArray salt = QByteArray::fromHex("101112131415161718191a1b1c1d1e1f");
    QByteArray kek(32, Qt::Uninitialized);
    const QByteArray password = passphrase.normalized(QString::NormalizationForm_KC).toUtf8();
    argon2id_hash_raw(2, 19456, 1, password.constData(), password.size(), salt.constData(),
                      salt.size(), kek.data(), kek.size());

    bool ok = false;
    const QByteArray iv = QByteArray::fromHex("202122232425262728292a2b");
    const QByteArray wrapped = Crypto::aesGcmEncrypt(kek, iv, dek, "noteflare:dek:v1", ok);
    if (!ok)
        return {};

    return QJsonObject{
        {"kdf", QJsonObject{{"name", "argon2id"},
                            {"salt", QString::fromLatin1(salt.toBase64())},
                            {"memoryKiB", 19456},
                            {"iterations", 2},
                            {"parallelism", 1}}},
        {"wrappedDek", QString::fromLatin1((iv + wrapped).toBase64())},
        {"version", 1}};
}

// A tiny stand-in for the NoteFlare API. It serves the vault handshake and
// lets a test expire the session on the next note save.
class FakeServer : public QObject {
public:
    explicit FakeServer(const QJsonObject &vault) : m_vault(vault) {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this,
                        [this, socket] { readRequest(socket); });
                connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                    m_buffers.remove(socket);
                    socket->deleteLater();
                });
            }
        });
    }

    bool listen() { return m_server.listen(QHostAddress::LocalHost, 0); }

    QString url() const {
        return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort());
    }

    bool failNextSave = false;
    bool offline = false;
    // A reverse proxy in front of a stopped server answers 502/503/504
    // instead of dropping the connection.
    int saveStatus = 0;
    int notesStatus = 0;
    bool rejectToken = false;
    int saves = 0;
    int deletes = 0;
    QByteArray lastSaveBody;

private:
    void readRequest(QTcpSocket *socket) {
        m_buffers[socket] += socket->readAll();
        QByteArray &buffer = m_buffers[socket];
        const int headerEnd = buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0)
            return;

        const QByteArray head = buffer.left(headerEnd);
        int length = 0;
        for (const QByteArray &line : head.split('\n')) {
            const QByteArray trimmed = line.trimmed();
            if (trimmed.toLower().startsWith("content-length:"))
                length = trimmed.mid(15).trimmed().toInt();
        }
        if (buffer.size() < headerEnd + 4 + length)
            return;

        const QByteArray requestLine = head.left(head.indexOf("\r\n"));
        const QByteArray body = buffer.mid(headerEnd + 4, length);
        buffer.clear();
        handle(socket, requestLine, body);
    }

    void handle(QTcpSocket *socket, const QByteArray &requestLine, const QByteArray &body) {
        if (offline) {
            // No answer at all: the client sees a transport failure, like a
            // server that went away mid-session.
            socket->abort();
            return;
        }
        if (rejectToken) {
            respond(socket, 401, "{\"error\":\"unauthorized\"}");
            return;
        }
        const QList<QByteArray> parts = requestLine.split(' ');
        const QByteArray method = parts.value(0);
        const QByteArray target = parts.value(1);

        if (target == "/api/v1/me") {
            respond(socket, 200,
                    QJsonDocument(QJsonObject{{"email", "writer@example.com"},
                                              {"scope", "write"},
                                              {"attachments", true},
                                              {"hasVault", true}})
                        .toJson(QJsonDocument::Compact));
        } else if (target == "/api/v1/vault") {
            respond(socket, 200, QJsonDocument(m_vault).toJson(QJsonDocument::Compact));
        } else if (target.startsWith("/api/v1/notes") && method == "GET") {
            if (notesStatus) {
                respond(socket, notesStatus, "{\"error\":\"unavailable\"}");
                return;
            }
            respond(socket, 200, "[]");
        } else if (target.startsWith("/api/v1/notes/") && method == "PUT") {
            ++saves;
            lastSaveBody = body;
            if (saveStatus) {
                respond(socket, saveStatus, "{\"error\":\"unavailable\"}");
                return;
            }
            if (failNextSave) {
                failNextSave = false;
                respond(socket, 401,
                        QJsonDocument(QJsonObject{{"error", "unauthorized"},
                                                  {"message", "Session expired."}})
                            .toJson(QJsonDocument::Compact));
                return;
            }
            const QString id =
                QString::fromUtf8(target.mid(QByteArray("/api/v1/notes/").size()));
            const double now = double(QDateTime::currentMSecsSinceEpoch());
            // Echo the metadata back, as the real API does, so trashing and
            // archiving survive the save.
            const QJsonObject sent = QJsonDocument::fromJson(body).object();
            QJsonObject stored{{"id", id},
                               {"version", 1},
                               {"updatedAt", now},
                               {"createdAt", now},
                               {"position", sent.value("position")},
                               {"pinned", sent.value("pinned")},
                               {"archived", sent.value("archived")},
                               {"trashedAt", sent.value("trashedAt")}};
            respond(socket, 200, QJsonDocument(stored).toJson(QJsonDocument::Compact));
        } else if (target.startsWith("/api/v1/notes/") && method == "DELETE") {
            ++deletes;
            respond(socket, 200, "{}");
        } else {
            respond(socket, 404, "{\"error\":\"not_found\"}");
        }
    }

    static void respond(QTcpSocket *socket, int status, const QByteArray &body) {
        const QByteArray reason = status == 200 ? "OK" : "Unauthorized";
        QByteArray out = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
        out += "Content-Type: application/json\r\n";
        out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
        out += "Connection: close\r\n\r\n";
        out += body;
        socket->write(out);
        socket->disconnectFromHost();
    }

    QHash<QTcpSocket *, QByteArray> m_buffers;
    QTcpServer m_server;
    QJsonObject m_vault;
};

} // namespace

void NoteflareTests::initTestCase() {
    // Keep the test's saved connection out of the real config.
    QStandardPaths::setTestModeEnabled(true);
}

void NoteflareTests::init() {
    // Every test starts with no saved server, so a previous test's fake
    // server can't be contacted during construction.
    QFile::remove(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                  + QStringLiteral("/noteflare/config.json"));
}

void NoteflareTests::noteRoundTrip() {
    QJsonObject plain{
        {"title", "Trip to Đà Lạt"},
        {"body", "- [ ] Book flights\n- [ ] Pack a jacket"},
        {"color", "sky"},
        {"labels", QJsonArray{"travel", "summer"}}};

    QString ciphertext, iv, error;
    QVERIFY2(Crypto::encryptNote(kDek, "note-1", plain, ciphertext, iv, error),
             qPrintable(error));
    QVERIFY(!ciphertext.isEmpty());
    QVERIFY(!iv.isEmpty());

    QJsonObject decoded;
    QVERIFY2(Crypto::decryptNote(kDek, "note-1", ciphertext, iv, decoded, error), qPrintable(error));
    QCOMPARE(decoded, plain);
}

void NoteflareTests::ciphertextIsBoundToItsNote() {
    QJsonObject plain{{"title", "Home"}, {"body", "Backups at 03:00."}, {"color", "default"},
                      {"labels", QJsonArray()}};
    QString ciphertext, iv, error;
    QVERIFY(Crypto::encryptNote(kDek, "note-1", plain, ciphertext, iv, error));

    QJsonObject decoded;
    QVERIFY(!Crypto::decryptNote(kDek, "note-2", ciphertext, iv, decoded, error));
}

void NoteflareTests::blobRoundTrip() {
    QByteArray blob, bytes;
    QString type, name, error;

    const QByteArray image = QByteArray::fromHex("89504e470d0a1a0a") + QByteArray(64, 'x');
    QVERIFY2(Crypto::encryptBlob(kDek, "blob-1", image, "image/png", QString(), blob, error),
             qPrintable(error));
    QVERIFY(blob.size() > image.size());
    QVERIFY2(Crypto::decryptBlob(kDek, "blob-1", blob, bytes, type, name, error),
             qPrintable(error));
    QCOMPARE(bytes, image);
    QCOMPARE(type, QStringLiteral("image/png"));
    QVERIFY(name.isEmpty());

    const QByteArray file = QByteArray("a report, encrypted before upload\n");
    QVERIFY2(Crypto::encryptBlob(kDek, "blob-2", file, "application/pdf",
                                 QStringLiteral("report final.pdf"), blob, error),
             qPrintable(error));
    QVERIFY2(Crypto::decryptBlob(kDek, "blob-2", blob, bytes, type, name, error),
             qPrintable(error));
    QCOMPARE(bytes, file);
    QCOMPARE(type, QStringLiteral("application/pdf"));
    QCOMPARE(name, QStringLiteral("report final.pdf"));
}

void NoteflareTests::blobCiphertextIsBoundToItsId() {
    QByteArray blob, bytes;
    QString type, name, error;
    QVERIFY(Crypto::encryptBlob(kDek, "blob-1", QByteArray("secret"), "image/png", QString(),
                                blob, error));
    QVERIFY(!Crypto::decryptBlob(kDek, "blob-2", blob, bytes, type, name, error));
}

void NoteflareTests::shareRoundTrip() {
    Crypto::SealedShare share;
    QString error;
    QVERIFY2(Crypto::sealShare(QStringLiteral("Trip to Đà Lạt"),
                               QStringLiteral("## Before we go\n\n- [ ] Book flights"), share, error),
             qPrintable(error));

    // The server checks these shapes: id 22, key 43, both base64url.
    QCOMPARE(share.id.size(), 22);
    QCOMPARE(share.key.size(), 43);
    const QRegularExpression urlSafe(QStringLiteral("^[A-Za-z0-9_-]+$"));
    QVERIFY(urlSafe.match(share.id).hasMatch());
    QVERIFY(urlSafe.match(share.key).hasMatch());

    QJsonObject plaintext;
    QVERIFY2(Crypto::openShare(share, plaintext, error), qPrintable(error));
    QCOMPARE(plaintext.value("title").toString(), QStringLiteral("Trip to Đà Lạt"));
    QCOMPARE(plaintext.value("body").toString(),
             QStringLiteral("## Before we go\n\n- [ ] Book flights"));
}

void NoteflareTests::shareIsBoundToItsId() {
    Crypto::SealedShare share;
    QString error;
    QVERIFY(Crypto::sealShare(QStringLiteral("Home"), QStringLiteral("Backups at 03:00."), share,
                              error));

    Crypto::SealedShare moved = share;
    moved.id = QString(22, QLatin1Char('A'));
    QJsonObject plaintext;
    QVERIFY(!Crypto::openShare(moved, plaintext, error));
}

void NoteflareTests::hkdfMatchesRfc5869() {
    const QByteArray ikm = QByteArray::fromHex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b");
    const QByteArray salt = QByteArray::fromHex("000102030405060708090a0b0c");
    const QByteArray info = QByteArray::fromHex("f0f1f2f3f4f5f6f7f8f9");
    const QByteArray expected = QByteArray::fromHex(
        "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf"
        "34007208d5b887185865");
    QCOMPARE(Crypto::hkdfSha256(ikm, salt, info, 42), expected);
}

void NoteflareTests::recoveryCodeIsNormalized() {
    QCOMPARE(Crypto::normalizeRecoveryCode("abcd-efgh ijkl"), QStringLiteral("ABCDEFGH1JK1"));
    QCOMPARE(Crypto::normalizeRecoveryCode("O0oO Ii Ll 1"), QStringLiteral("000011111"));
}

void NoteflareTests::passphraseUnlocksTheVault() {
    const QJsonObject vault = vaultWith(kDek, "correct horse battery staple");
    QVERIFY(!vault.isEmpty());

    QByteArray dek;
    QString error;
    QVERIFY2(Crypto::unlockWithPassphrase(vault, "correct horse battery staple", dek, error),
             qPrintable(error));
    QCOMPARE(dek, kDek);
}

void NoteflareTests::wrongPassphraseIsRefused() {
    const QJsonObject vault = vaultWith(kDek, "correct horse battery staple");
    QVERIFY(!vault.isEmpty());

    QByteArray dek;
    QString error;
    QVERIFY(!Crypto::unlockWithPassphrase(vault, "wrong", dek, error));
    QVERIFY(!error.isEmpty());
}

void NoteflareTests::weakKdfIsRefused() {
    QJsonObject kdf{{"name", "argon2id"},
                    {"salt", QString::fromLatin1(QByteArray(16, 'x').toBase64())},
                    {"memoryKiB", 1024},
                    {"iterations", 1},
                    {"parallelism", 1}};
    QString error;
    QVERIFY(!Crypto::validateKdf(kdf, error));
    QVERIFY(!error.isEmpty());

    kdf["memoryKiB"] = 19456;
    kdf["iterations"] = 2;
    QVERIFY(Crypto::validateKdf(kdf, error));

    kdf["name"] = "scrypt";
    QVERIFY(!Crypto::validateKdf(kdf, error));
}

void NoteflareTests::mergeKeepsChangesFromBothSides() {
    QString merged;
    QVERIFY(Merge::text("a\nb\nc", "a\nB\nc", "a\nb\nc\nd", merged));
    QCOMPARE(merged, QStringLiteral("a\nB\nc\nd"));
}

void NoteflareTests::mergeRefusesOverlappingLines() {
    QString merged;
    QVERIFY(!Merge::text("a\nb\nc", "a\nmine\nc", "a\ntheirs\nc", merged));
}

void NoteflareTests::mergeAppliesTheSameEditOnce() {
    QString merged;
    QVERIFY(Merge::text("a\nb\nc", "a\nB\nc", "a\nB\nc", merged));
    QCOMPARE(merged, QStringLiteral("a\nB\nc"));
}

void NoteflareTests::mergeCombinesInsertionsAtDifferentPlaces() {
    QString merged;
    QVERIFY(Merge::text("a\nb", "x\na\nb", "a\nb\ny", merged));
    QCOMPARE(merged, QStringLiteral("x\na\nb\ny"));
}

void NoteflareTests::urlIsNormalized() {
    QCOMPARE(Api::normalizeUrl("notes.example.com"), QStringLiteral("https://notes.example.com"));
    QCOMPARE(Api::normalizeUrl(" https://notes.example.com/api/v1/ "),
             QStringLiteral("https://notes.example.com"));
    QCOMPARE(Api::normalizeUrl("http://localhost:8787/api"), QStringLiteral("http://localhost:8787"));
    QCOMPARE(Api::normalizeUrl(""), QString());
    QCOMPARE(Api::normalizeUrl("ftp://example.com"), QString());
}

void NoteflareTests::requestUrlKeepsTheQuery() {
    const QUrl base(QStringLiteral("https://notes.example.com/api/v1"));
    const QUrl notes = Api::requestUrl(base, QStringLiteral("/notes?since=0"));
    QCOMPARE(notes.toString(), QStringLiteral("https://notes.example.com/api/v1/notes?since=0"));
    QCOMPARE(notes.query(), QStringLiteral("since=0"));
    QVERIFY(!notes.path().contains(QLatin1Char('%')));
    QCOMPARE(Api::requestUrl(base, QStringLiteral("/notes/f9bf")).path(),
             QStringLiteral("/api/v1/notes/f9bf"));
}

void NoteflareTests::httpFailuresAreExplained() {
    QVERIFY(Api::describeFailure(401, "unauthorized", {}).contains("token"));
    QVERIFY(Api::describeFailure(403, "forbidden", {}).contains("read-only"));
    QVERIFY(Api::describeFailure(413, "too_large", {}).contains("large"));
    QCOMPARE(Api::describeFailure(418, "teapot", "short and stout"),
             QStringLiteral("short and stout"));
}

void NoteflareTests::markdownBecomesHtml() {
    const QString html =
        Markdown::render("# Hello\n\n- one\n- two\n\n[a link](https://example.com)");
    QVERIFY(html.contains("Hello"));
    QVERIFY(html.contains("one"));
    QVERIFY(html.contains("https://example.com"));
}

void NoteflareTests::markdownLinksFollowTheAccent() {
    const QString html =
        Markdown::render("[a link](https://example.com)", "#ff8800");
    QVERIFY(html.contains("https://example.com"));
    QVERIFY(html.contains("color:#ff8800"));
    QVERIFY(!html.contains("color:#0000ff"));
}

void NoteflareTests::hashtagsComeFromVisibleNotes() {
    Backend backend;
    backend.seedDemo();

    auto collect = [](const QVariantList &tags) {
        QStringList names;
        QHash<QString, int> counts;
        for (const QVariant &value : tags) {
            const QVariantMap tag = value.toMap();
            const QString name = tag.value("name").toString();
            names.append(name);
            counts.insert(name, tag.value("count").toInt());
        }
        return qMakePair(names, counts);
    };

    auto [names, counts] = collect(backend.hashtags());
    QCOMPARE(names, QStringList({"books", "home", "summer", "tech", "travel"}));
    QCOMPARE(counts.value("home"), 2);
    QCOMPARE(counts.value("books"), 1);

    // Moving the only note that carries "tech" out of the way removes the tag
    // and drops the "home" count, without a server round trip.
    backend.selectNote(QStringLiteral("8c0b4e18-1f1a-4a8c-9a99-1f0e2a1d1004"));
    backend.trashSelected();
    auto [after, afterCounts] = collect(backend.hashtags());
    QCOMPARE(after, QStringList({"books", "home", "summer", "travel"}));
    QCOMPARE(afterCounts.value("home"), 1);
}

void NoteflareTests::draftSurvivesLostConnection() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QVERIFY(backend.canWrite());

    backend.newNote();
    backend.setDraftTitle(QStringLiteral("Half-written"));
    backend.setDraftBody(QStringLiteral("This line must survive the lost connection."));
    QVERIFY(backend.dirty());

    // The server expires the session while the note is being saved.
    server.failNextSave = true;
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);

    // The passphrase screen is back, but the draft, its selection and the key
    // are all still here instead of being thrown away by a lock.
    QCOMPARE(backend.draftTitle(), QStringLiteral("Half-written"));
    QCOMPARE(backend.draftBody(), QStringLiteral("This line must survive the lost connection."));
    QVERIFY(backend.dirty());
    QVERIFY(backend.hasSelection());
    QVERIFY(!backend.error().isEmpty());

    // Re-authenticating saves the kept draft on its own.
    backend.reconnect(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);

    QCOMPARE(server.saves, 2);
    QCOMPARE(backend.draftTitle(), QStringLiteral("Half-written"));
    QCOMPARE(backend.draftBody(), QStringLiteral("This line must survive the lost connection."));
}

void NoteflareTests::draftSurvivesOfflineSave() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);

    backend.newNote();
    backend.setDraftTitle(QStringLiteral("Offline draft"));
    backend.setDraftBody(QStringLiteral("Written while the server was unreachable."));
    QVERIFY(backend.dirty());

    // The server disappears just as the note is saved.
    server.offline = true;
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    QCOMPARE(backend.draftBody(), QStringLiteral("Written while the server was unreachable."));
    QVERIFY(backend.dirty());

    // Re-authenticating still works offline, but the retry can't reach the
    // server yet: the draft stays put and the editor stays open offline.
    QStringList states;
    QObject::connect(&backend, &Backend::stateChanged, &backend,
                     [&backend, &states] { states.append(backend.state()); });
    states.clear();
    backend.reconnect(passphrase);
    QTRY_VERIFY_WITH_TIMEOUT(states.contains(QStringLiteral("ready")), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(backend.offline(), 5000);
    QCOMPARE(backend.state(), QStringLiteral("ready"));
    QCOMPARE(backend.draftBody(), QStringLiteral("Written while the server was unreachable."));
    QVERIFY(backend.dirty());

    // Back online, an explicit Save asks for the passphrase again and then
    // saves the kept draft.
    server.offline = false;
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    backend.reconnect(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
    QCOMPARE(backend.draftBody(), QStringLiteral("Written while the server was unreachable."));
    QCOMPARE(server.saves, 1);
}

void NoteflareTests::gatewayErrorAsksForThePassphrase() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);

    backend.newNote();
    backend.setDraftTitle(QStringLiteral("Behind a proxy"));
    backend.setDraftBody(QStringLiteral("The gateway answered instead of the server."));
    QVERIFY(backend.dirty());

    // The tunnel is down, so the proxy answers 502. This must ask for the
    // passphrase just like a dropped connection, not show a plain error.
    server.saveStatus = 502;
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    QVERIFY(backend.offline());
    QVERIFY(backend.dirty());
    QCOMPARE(backend.draftBody(), QStringLiteral("The gateway answered instead of the server."));

    // The server comes back; the same passphrase reconnects and saves.
    server.saveStatus = 0;
    backend.reconnect(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
    QVERIFY(!backend.offline());
    QCOMPARE(server.saves, 2);

    // Cloudflare's origin errors are the same lost connection to the user.
    backend.setDraftBody(QStringLiteral("Still behind a broken proxy."));
    QVERIFY(backend.dirty());
    server.saveStatus = 522;
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    QVERIFY(backend.offline());
    server.saveStatus = 0;
    backend.reconnect(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
    QCOMPARE(server.saves, 4);
}

void NoteflareTests::offlineRefreshKeepsTheEditorOpen() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    // Let the refresh that unlock starts finish, so the failing refresh below
    // is the one this test means to send.
    QTest::qWait(500);

    backend.newNote();
    backend.setDraftTitle(QStringLiteral("Still writing"));
    backend.setDraftBody(QStringLiteral("A refresh must not throw this away."));
    QVERIFY(backend.dirty());

    // A background refresh fails while the note is being written. The editor
    // stays put; only an explicit Save asks for the passphrase.
    server.notesStatus = 502;
    backend.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(backend.offline(), 5000);
    QCOMPARE(backend.state(), QStringLiteral("ready"));
    QVERIFY(backend.dirty());
    QCOMPARE(backend.draftBody(), QStringLiteral("A refresh must not throw this away."));

    // Dismissing the prompt keeps the draft and the editor usable offline.
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    backend.stayOffline();
    QCOMPARE(backend.state(), QStringLiteral("ready"));
    QVERIFY(backend.offline());
    QVERIFY(backend.dirty());
    QCOMPARE(backend.draftBody(), QStringLiteral("A refresh must not throw this away."));

    // Editing continues, and the next explicit Save asks again instead of
    // silently retrying forever.
    backend.setDraftBody(QStringLiteral("Still writing while offline."));
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    QVERIFY(backend.dirty());
    QCOMPARE(backend.draftBody(), QStringLiteral("Still writing while offline."));
}

void NoteflareTests::offlineActionsStayLocal() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);

    backend.newNote();
    backend.setDraftTitle(QStringLiteral("Pinned on a train"));
    backend.setDraftBody(QStringLiteral("This note was saved before the tunnel closed."));
    backend.saveDraft();
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
    QCOMPARE(server.saves, 1);

    // Pinning is a local action: it must not interrupt the editor with the
    // passphrase screen just because the server is unreachable.
    server.offline = true;
    backend.togglePinned();
    QCOMPARE(backend.state(), QStringLiteral("ready"));
    QTRY_VERIFY_WITH_TIMEOUT(backend.offline(), 5000);
    QVERIFY(backend.draftPinned());
    QVERIFY(backend.dirty());
    QCOMPARE(backend.draftBody(),
             QStringLiteral("This note was saved before the tunnel closed."));

    // The pin is still pending, so an explicit Save asks to reconnect and
    // then sends it with the rest of the draft.
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    QVERIFY(backend.draftPinned());
    QVERIFY(backend.dirty());

    server.offline = false;
    backend.reconnect(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
    QVERIFY(!backend.offline());
    QCOMPARE(server.saves, 2);
    const QJsonObject sent = QJsonDocument::fromJson(server.lastSaveBody).object();
    QVERIFY(sent.contains("ciphertext"));
    QVERIFY(sent.value("pinned").toBool());
}

void NoteflareTests::emptyTrashDeletesEveryTrashedNote() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTest::qWait(500);

    QStringList ids;
    for (int i = 0; i < 3; ++i) {
        backend.newNote();
        backend.setDraftTitle(QStringLiteral("Note %1").arg(i));
        backend.setDraftBody(QStringLiteral("Body %1").arg(i));
        backend.saveDraft();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
        ids.append(backend.selectedId());
        QVERIFY(!ids.last().isEmpty());
    }
    QCOMPARE(server.saves, 3);

    // Two notes go to the trash; the third stays where it is.
    for (int i = 0; i < 2; ++i) {
        backend.selectNote(ids.at(i));
        backend.trashSelected();
        QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty() && !backend.saving(), 5000);
    }

    backend.setFilter(QStringLiteral("trash"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.count(), 2, 5000);
    QCOMPARE(backend.trashCount(), 2);

    backend.emptyTrash();
    QTRY_COMPARE_WITH_TIMEOUT(server.deletes, 2, 5000);
    QTRY_COMPARE_WITH_TIMEOUT(backend.count(), 0, 5000);
    QCOMPARE(backend.trashCount(), 0);
    QVERIFY(!backend.saving());
    QCOMPARE(backend.notice(), QStringLiteral("Trash emptied"));

    // Only the trashed notes were deleted.
    backend.setFilter(QStringLiteral("notes"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.count(), 1, 5000);
}

void NoteflareTests::rejectedTokenAsksForANewOne() {
    const QString passphrase = QStringLiteral("correct horse battery staple");
    FakeServer server(vaultWith(kDek, passphrase));
    QVERIFY(server.listen());

    Backend backend;
    backend.connectServer(server.url(), QStringLiteral("nf_test"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("locked"), 5000);
    backend.unlock(passphrase);
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);

    backend.newNote();
    backend.setDraftTitle(QStringLiteral("Token revoked"));
    backend.setDraftBody(QStringLiteral("The draft must survive a rejected token."));
    QVERIFY(backend.dirty());

    // The token is revoked. A passphrase can't fix that, so the reconnect
    // screen has to offer a new token instead of looping.
    server.rejectToken = true;
    backend.saveDraft();
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("reconnect"), 5000);
    QVERIFY(backend.tokenRejected());
    QVERIFY(backend.dirty());
    QCOMPARE(backend.draftBody(), QStringLiteral("The draft must survive a rejected token."));

    // A fresh token reopens the server and the kept draft is saved.
    server.rejectToken = false;
    backend.reconnectWithToken(QStringLiteral("nf_new_token"));
    QTRY_COMPARE_WITH_TIMEOUT(backend.state(), QStringLiteral("ready"), 15000);
    QTRY_VERIFY_WITH_TIMEOUT(!backend.dirty(), 5000);
    QVERIFY(!backend.tokenRejected());
    QCOMPARE(backend.draftBody(), QStringLiteral("The draft must survive a rejected token."));
    QCOMPARE(server.saves, 1);
}

QTEST_MAIN(NoteflareTests)
#include "tests.moc"
