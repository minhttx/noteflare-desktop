#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

// NoteFlare's encryption format, implemented on the client so the server only
// ever stores ciphertext. Everything here is pure: no network, no files.
namespace Crypto {

// Checks the KDF parameters a server offered. A hostile server could lower
// them to make passphrase guessing cheap, so weak or unknown parameters are
// refused before Argon2id ever runs.
bool validateKdf(const QJsonObject &kdf, QString &error);

// Runs Argon2id over the NFKC-normalized passphrase and unwraps the data key
// with it. The key is 32 bytes; a failed tag check means the passphrase (or
// recovery code) is wrong.
bool unlockWithPassphrase(const QJsonObject &vault, const QString &passphrase, QByteArray &dek,
                          QString &error);
bool unlockWithRecoveryCode(const QJsonObject &vault, const QString &code, QByteArray &dek,
                            QString &error);

// Note plaintext is JSON {title, body, color, labels}; a fresh random IV is
// made for every write and the note id is bound in as associated data.
bool encryptNote(const QByteArray &dek, const QString &id, const QJsonObject &plaintext,
                 QString &ciphertext, QString &iv, QString &error);
bool decryptNote(const QByteArray &dek, const QString &id, const QString &ciphertext,
                 const QString &iv, QJsonObject &plaintext, QString &error);

// Attachments share the data key and bind their id as associated data, so the
// server can neither read them nor swap one for another. The plaintext starts
// with a small header, so even the file name and type stay secret:
//   image: [type length][type][bytes]
//   file:  [0][header length, big endian][{"name","type"}][bytes]
// Pass an empty name for an image, exactly like NoteFlare's own clients.
bool encryptBlob(const QByteArray &dek, const QString &id, const QByteArray &bytes,
                 const QString &type, const QString &name, QByteArray &blob, QString &error);
bool decryptBlob(const QByteArray &dek, const QString &id, const QByteArray &blob,
                 QByteArray &bytes, QString &type, QString &name, QString &error);

// A shared link is a read-only snapshot of one note: its title and body are
// sealed with a fresh random key that lives only in the URL fragment, so the
// server cannot read the snapshot. The share id is bound in as associated
// data, exactly like NoteFlare's own web app.
struct SealedShare {
    QString id;         // 22 base64url characters, from 16 random bytes
    QString key;        // 43 base64url characters, from 32 random bytes
    QString ciphertext; // base64 of the AES-256-GCM output
    QString iv;         // base64 of the 12-byte nonce
};
bool sealShare(const QString &title, const QString &body, SealedShare &share, QString &error);
bool openShare(const SealedShare &share, QJsonObject &plaintext, QString &error);

// The recovery code is printed in groups; only its digits and capital letters
// matter, with O and I/L read as 0 and 1.
QString normalizeRecoveryCode(const QString &code);

// Exposed so tests can wrap a key the way a vault does, and so the pieces
// can be checked apart from Argon2.
QByteArray aesGcmEncrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &plaintext,
                         const QByteArray &aad, bool &ok);
QByteArray aesGcmDecrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &ciphertext,
                         const QByteArray &aad, bool &ok);
QByteArray hkdfSha256(const QByteArray &ikm, const QByteArray &salt, const QByteArray &info,
                      int length);

} // namespace Crypto
