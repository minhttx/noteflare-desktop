#include "crypto.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonValue>
#include <QMessageAuthenticationCode>

#include <argon2.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include <climits>

namespace {

QString tr(const char *text) {
    return QCoreApplication::translate("Crypto", text);
}

constexpr int kDekBytes = 32;
constexpr int kIvBytes = 12;
constexpr int kTagBytes = 16;
constexpr int kSaltBytes = 16;

// The OpenSSL EVP API wants separate pointers for ciphertext and tag, while
// the format stores them appended, so both directions split at the end.
QByteArray gcm(const QByteArray &key, const QByteArray &iv, const QByteArray &input,
               const QByteArray &aad, bool encrypt, bool &ok) {
    ok = false;
    if (key.size() != 32 || iv.size() != kIvBytes)
        return {};

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        return {};

    QByteArray output(input.size() + kTagBytes, Qt::Uninitialized);
    int written = 0, final = 0;
    bool fine = EVP_CipherInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr, encrypt) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvBytes, nullptr) == 1
        && EVP_CipherInit_ex(ctx, nullptr, nullptr,
                             reinterpret_cast<const unsigned char *>(key.constData()),
                             reinterpret_cast<const unsigned char *>(iv.constData()), encrypt) == 1;

    if (fine && !aad.isEmpty())
        fine = EVP_CipherUpdate(ctx, nullptr, &written,
                                reinterpret_cast<const unsigned char *>(aad.constData()),
                                aad.size()) == 1;

    if (fine) {
        if (encrypt) {
            fine = EVP_CipherUpdate(ctx, reinterpret_cast<unsigned char *>(output.data()), &written,
                                    reinterpret_cast<const unsigned char *>(input.constData()),
                                    input.size()) == 1;
        } else {
            if (input.size() < kTagBytes) {
                fine = false;
            } else {
                fine = EVP_CipherUpdate(ctx, reinterpret_cast<unsigned char *>(output.data()), &written,
                                        reinterpret_cast<const unsigned char *>(input.constData()),
                                        input.size() - kTagBytes) == 1;
                // The tag is checked when the final block is processed, so it
                // has to be set before the call.
                fine = fine
                    && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTagBytes,
                                           const_cast<char *>(input.constData() + input.size() - kTagBytes)) == 1;
            }
        }
    }

    if (fine) {
        fine = EVP_CipherFinal_ex(ctx, reinterpret_cast<unsigned char *>(output.data()) + written,
                                  &final) == 1;
        written += final;
    }

    if (fine && encrypt)
        fine = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTagBytes, output.data() + written) == 1;
    if (fine && encrypt)
        written += kTagBytes;

    EVP_CIPHER_CTX_free(ctx);
    if (!fine) {
        return {};
    }
    output.resize(written);
    ok = true;
    return output;
}

bool decode(const QString &base64, QByteArray &out) {
    out = QByteArray::fromBase64(base64.toLatin1(),
                                 QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    return !out.isEmpty() || base64.isEmpty();
}

// Wraps or unwraps the 32-byte data key with the key derived from the
// passphrase. The associated data keeps a wrapped key from being replayed as
// something else.
bool unwrapKey(const QByteArray &kek, const QString &wrapped, QByteArray &dek, QString &error) {
    QByteArray blob;
    if (!decode(wrapped, blob) || blob.size() < kIvBytes + kTagBytes) {
        error = tr("The vault key on the server is damaged.");
        return false;
    }
    bool ok = false;
    const QByteArray key = Crypto::aesGcmDecrypt(kek, blob.left(kIvBytes), blob.mid(kIvBytes),
                                                 "noteflare:dek:v1", ok);
    if (!ok || key.size() != kDekBytes) {
        error = tr("That passphrase doesn't unlock this vault.");
        return false;
    }
    dek = key;
    return true;
}

bool vaultKey(const QJsonObject &vault, const QString &passphrase, QByteArray &kek, QString &error) {
    const QJsonObject kdf = vault.value("kdf").toObject();
    if (!Crypto::validateKdf(kdf, error))
        return false;

    QByteArray salt;
    if (!decode(kdf.value("salt").toString(), salt)) {
        error = tr("The vault's salt is damaged.");
        return false;
    }

    const QByteArray password =
        passphrase.normalized(QString::NormalizationForm_KC).toUtf8();
    kek.resize(kDekBytes);
    const int rc = argon2id_hash_raw(kdf.value("iterations").toInt(),
                                     kdf.value("memoryKiB").toInt(),
                                     kdf.value("parallelism").toInt(), password.constData(),
                                     password.size(), salt.constData(), salt.size(), kek.data(),
                                     kek.size());
    if (rc != ARGON2_OK) {
        kek.clear();
        error = tr("The passphrase could not be derived: %1").arg(QString::fromLatin1(argon2_error_message(rc)));
        return false;
    }
    return true;
}

} // namespace

namespace Crypto {

bool validateKdf(const QJsonObject &kdf, QString &error) {
    const QString name = kdf.value("name").toString();
    const int memory = kdf.value("memoryKiB").toInt();
    const int iterations = kdf.value("iterations").toInt();
    const int parallelism = kdf.value("parallelism").toInt();

    // The minimums are NoteFlare's (Argon2id, 19 MiB, 2 passes). The maximums
    // stop a server from asking for a derivation that would exhaust memory.
    if (name != QStringLiteral("argon2id") || memory < 19456 || memory > 4 * 1024 * 1024
        || iterations < 2 || iterations > 64 || parallelism < 1 || parallelism > 16) {
        error = tr("This vault uses encryption parameters this app won't accept.");
        return false;
    }

    QByteArray salt;
    if (!decode(kdf.value("salt").toString(), salt) || salt.size() < kSaltBytes) {
        error = tr("The vault's salt is damaged.");
        return false;
    }
    return true;
}

bool unlockWithPassphrase(const QJsonObject &vault, const QString &passphrase, QByteArray &dek,
                          QString &error) {
    const QString wrapped = vault.value("wrappedDek").toString();
    if (wrapped.isEmpty()) {
        error = tr("This account has no vault key. Set up NoteFlare in the web app first.");
        return false;
    }

    QByteArray kek;
    if (!vaultKey(vault, passphrase, kek, error))
        return false;
    const bool ok = unwrapKey(kek, wrapped, dek, error);
    OPENSSL_cleanse(kek.data(), kek.size());
    return ok;
}

bool unlockWithRecoveryCode(const QJsonObject &vault, const QString &code, QByteArray &dek,
                            QString &error) {
    const QString wrapped = vault.value("recoveryDek").toString();
    if (wrapped.isEmpty()) {
        error = tr("This vault has no recovery code.");
        return false;
    }

    const QByteArray ikm = normalizeRecoveryCode(code).toLatin1();
    if (ikm.isEmpty()) {
        error = tr("That recovery code doesn't unlock this vault.");
        return false;
    }

    QByteArray kek = hkdfSha256(ikm, "noteflare:recovery:v1", {}, kDekBytes);
    const bool ok = unwrapKey(kek, wrapped, dek, error);
    OPENSSL_cleanse(kek.data(), kek.size());
    if (!ok)
        error = tr("That recovery code doesn't unlock this vault.");
    return ok;
}

bool encryptNote(const QByteArray &dek, const QString &id, const QJsonObject &plaintext,
                 QString &ciphertext, QString &iv, QString &error) {
    if (dek.size() != kDekBytes) {
        error = tr("The vault is locked.");
        return false;
    }

    QByteArray nonce(kIvBytes, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(nonce.data()), nonce.size()) != 1) {
        error = tr("This system's random number generator failed.");
        return false;
    }

    bool ok = false;
    const QByteArray data = aesGcmEncrypt(dek, nonce, QJsonDocument(plaintext).toJson(QJsonDocument::Compact),
                                          "note:" + id.toUtf8(), ok);
    if (!ok) {
        error = tr("The note could not be encrypted.");
        return false;
    }
    ciphertext = QString::fromLatin1(data.toBase64());
    iv = QString::fromLatin1(nonce.toBase64());
    return true;
}

bool decryptNote(const QByteArray &dek, const QString &id, const QString &ciphertext,
                 const QString &iv, QJsonObject &plaintext, QString &error) {
    if (dek.size() != kDekBytes) {
        error = tr("The vault is locked.");
        return false;
    }

    QByteArray nonce, data;
    if (!decode(iv, nonce) || nonce.size() != kIvBytes || !decode(ciphertext, data)) {
        error = tr("This note's encrypted content is damaged.");
        return false;
    }

    bool ok = false;
    const QByteArray clear = aesGcmDecrypt(dek, nonce, data, "note:" + id.toUtf8(), ok);
    if (!ok) {
        error = tr("This note could not be decrypted with this vault key.");
        return false;
    }

    QJsonParseError parse{};
    const QJsonDocument document = QJsonDocument::fromJson(clear, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        error = tr("This note's content is not valid NoteFlare JSON.");
        return false;
    }
    plaintext = document.object();
    return true;
}

namespace {
constexpr int kMaxBlobBytes = 10 * 1024 * 1024;
constexpr int kMaxTypeBytes = 255;
constexpr int kMaxNameChars = 255;
}

bool encryptBlob(const QByteArray &dek, const QString &id, const QByteArray &bytes,
                 const QString &type, const QString &name, QByteArray &blob, QString &error) {
    if (dek.size() != kDekBytes) {
        error = tr("The vault is locked.");
        return false;
    }
    if (bytes.size() > kMaxBlobBytes) {
        error = tr("That file is too large to attach (10 MB at most).");
        return false;
    }

    QByteArray head;
    if (name.isEmpty()) {
        const QByteArray typeBytes = type.toUtf8();
        if (typeBytes.isEmpty() || typeBytes.size() > kMaxTypeBytes) {
            error = tr("That file type can't be attached.");
            return false;
        }
        head.append(static_cast<char>(typeBytes.size()));
        head.append(typeBytes);
    } else {
        const QJsonObject meta{{"name", name.left(kMaxNameChars)},
                               {"type", type.left(kMaxTypeBytes)}};
        const QByteArray json = QJsonDocument(meta).toJson(QJsonDocument::Compact);
        head.append('\0');
        head.append(static_cast<char>((json.size() >> 8) & 0xff));
        head.append(static_cast<char>(json.size() & 0xff));
        head.append(json);
    }

    QByteArray nonce(kIvBytes, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(nonce.data()), nonce.size()) != 1) {
        error = tr("This system's random number generator failed.");
        return false;
    }

    bool ok = false;
    const QByteArray cipher = aesGcmEncrypt(dek, nonce, head + bytes,
                                            "blob:" + id.toUtf8(), ok);
    if (!ok) {
        error = tr("The attachment could not be encrypted.");
        return false;
    }
    blob = nonce + cipher;
    return true;
}

bool decryptBlob(const QByteArray &dek, const QString &id, const QByteArray &blob,
                 QByteArray &bytes, QString &type, QString &name, QString &error) {
    if (dek.size() != kDekBytes) {
        error = tr("The vault is locked.");
        return false;
    }
    if (blob.size() <= kIvBytes + kTagBytes) {
        error = tr("This attachment's encrypted content is damaged.");
        return false;
    }

    bool ok = false;
    const QByteArray clear = aesGcmDecrypt(dek, blob.left(kIvBytes), blob.mid(kIvBytes),
                                           "blob:" + id.toUtf8(), ok);
    if (!ok || clear.isEmpty()) {
        error = tr("This attachment couldn't be decrypted with this vault key.");
        return false;
    }

    type.clear();
    name.clear();
    const int typeLength = uchar(clear.at(0));
    if (typeLength == 0) {
        if (clear.size() < 3) {
            error = tr("This attachment's encrypted content is damaged.");
            return false;
        }
        const int end = 3 + ((uchar(clear.at(1)) << 8) | uchar(clear.at(2)));
        if (end > clear.size()) {
            error = tr("This attachment's encrypted content is damaged.");
            return false;
        }
        const QJsonObject meta = QJsonDocument::fromJson(clear.mid(3, end - 3)).object();
        name = meta.value("name").toString().left(kMaxNameChars);
        type = meta.value("type").toString();
        bytes = clear.mid(end);
    } else {
        if (1 + typeLength > clear.size()) {
            error = tr("This attachment's encrypted content is damaged.");
            return false;
        }
        type = QString::fromUtf8(clear.mid(1, typeLength));
        bytes = clear.mid(1 + typeLength);
    }
    return true;
}

QString normalizeRecoveryCode(const QString &code) {
    QString out;
    for (QChar c : code) {
        const QChar upper = c.toUpper();
        if (upper >= QLatin1Char('0') && upper <= QLatin1Char('9')) {
            out.append(upper);
        } else if (upper >= QLatin1Char('A') && upper <= QLatin1Char('Z')) {
            if (upper == QLatin1Char('O'))
                out.append(QLatin1Char('0'));
            else if (upper == QLatin1Char('I') || upper == QLatin1Char('L'))
                out.append(QLatin1Char('1'));
            else
                out.append(upper);
        }
    }
    return out;
}

QByteArray aesGcmEncrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &plaintext,
                         const QByteArray &aad, bool &ok) {
    return gcm(key, iv, plaintext, aad, true, ok);
}

QByteArray aesGcmDecrypt(const QByteArray &key, const QByteArray &iv, const QByteArray &ciphertext,
                         const QByteArray &aad, bool &ok) {
    return gcm(key, iv, ciphertext, aad, false, ok);
}

namespace {
QString base64Url(const QByteArray &bytes) {
    return QString::fromLatin1(
        bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

bool fromBase64Url(const QString &text, QByteArray &out) {
    out = QByteArray::fromBase64(text.toLatin1(),
                                 QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    return !out.isEmpty() || text.isEmpty();
}
} // namespace

bool sealShare(const QString &title, const QString &body, SealedShare &share, QString &error) {
    QByteArray idBytes(16, Qt::Uninitialized);
    QByteArray keyBytes(kDekBytes, Qt::Uninitialized);
    QByteArray nonce(kIvBytes, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(idBytes.data()), idBytes.size()) != 1
        || RAND_bytes(reinterpret_cast<unsigned char *>(keyBytes.data()), keyBytes.size()) != 1
        || RAND_bytes(reinterpret_cast<unsigned char *>(nonce.data()), nonce.size()) != 1) {
        error = tr("This system's random number generator failed.");
        return false;
    }

    share.id = base64Url(idBytes);
    share.key = base64Url(keyBytes);

    const QJsonObject snapshot{{"title", title}, {"body", body}};
    bool ok = false;
    const QByteArray data =
        aesGcmEncrypt(keyBytes, nonce, QJsonDocument(snapshot).toJson(QJsonDocument::Compact),
                      "share:" + share.id.toUtf8(), ok);
    OPENSSL_cleanse(keyBytes.data(), keyBytes.size());
    OPENSSL_cleanse(idBytes.data(), idBytes.size());
    if (!ok) {
        error = tr("The share link could not be encrypted.");
        return false;
    }

    share.ciphertext = QString::fromLatin1(data.toBase64());
    share.iv = QString::fromLatin1(nonce.toBase64());
    return true;
}

bool openShare(const SealedShare &share, QJsonObject &plaintext, QString &error) {
    QByteArray key, nonce, data;
    if (!fromBase64Url(share.key, key) || key.size() != kDekBytes || !decode(share.iv, nonce)
        || nonce.size() != kIvBytes || !decode(share.ciphertext, data)) {
        error = tr("This share link is damaged.");
        return false;
    }

    bool ok = false;
    const QByteArray clear = aesGcmDecrypt(key, nonce, data, "share:" + share.id.toUtf8(), ok);
    OPENSSL_cleanse(key.data(), key.size());
    if (!ok) {
        error = tr("This share link's key doesn't match its content.");
        return false;
    }

    QJsonParseError parse{};
    const QJsonDocument document = QJsonDocument::fromJson(clear, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        error = tr("This share link's content is damaged.");
        return false;
    }
    plaintext = document.object();
    return true;
}

// HKDF-SHA256 (RFC 5869), used only for the recovery code, which is a high
// entropy secret already and so needs no stretching.
QByteArray hkdfSha256(const QByteArray &ikm, const QByteArray &salt, const QByteArray &info,
                      int length) {
    if (length <= 0)
        return {};

    const QByteArray prk = QMessageAuthenticationCode::hash(ikm, salt, QCryptographicHash::Sha256);
    QByteArray out, previous;
    for (int counter = 1; out.size() < length && counter <= 255; ++counter) {
        QByteArray input = previous + info;
        input.append(static_cast<char>(counter));
        previous = QMessageAuthenticationCode::hash(input, prk, QCryptographicHash::Sha256);
        out.append(previous);
    }
    out.truncate(length);
    return out;
}

} // namespace Crypto
