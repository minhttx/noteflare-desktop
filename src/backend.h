#pragma once

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

class Api;
class QTimer;
template <typename T>
class QFutureWatcher;

// The whole client: connection settings, the vault key, the decoded notes,
// the draft being edited, and the sync and merge rules. QML only lays it out.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool reconnecting READ reconnecting NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    Q_PROPERTY(bool offline READ offline NOTIFY offlineChanged)
    Q_PROPERTY(bool tokenRejected READ tokenRejected NOTIFY tokenRejectedChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString server READ server NOTIFY serverChanged)
    Q_PROPERTY(QString token READ token NOTIFY tokenChanged)
    Q_PROPERTY(QString account READ account NOTIFY accountChanged)
    Q_PROPERTY(bool canWrite READ canWrite NOTIFY canWriteChanged)
    Q_PROPERTY(QString search READ search NOTIFY searchChanged)
    Q_PROPERTY(QString filter READ filter NOTIFY filterChanged)
    Q_PROPERTY(QVariantList notes READ notes NOTIFY notesChanged)
    Q_PROPERTY(QVariantList hashtags READ hashtags NOTIFY notesChanged)
    Q_PROPERTY(int count READ count NOTIFY notesChanged)
    Q_PROPERTY(int trashCount READ trashCount NOTIFY notesChanged)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY selectionChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString draftTitle READ draftTitle NOTIFY draftChanged)
    Q_PROPERTY(QString draftBody READ draftBody NOTIFY draftChanged)
    Q_PROPERTY(QString draftLabels READ draftLabels NOTIFY draftChanged)
    Q_PROPERTY(QString draftColor READ draftColor NOTIFY draftChanged)
    Q_PROPERTY(bool draftPinned READ draftPinned NOTIFY draftChanged)
    Q_PROPERTY(bool draftArchived READ draftArchived NOTIFY draftChanged)
    Q_PROPERTY(bool draftTrashed READ draftTrashed NOTIFY draftChanged)
    Q_PROPERTY(bool draftNew READ draftNew NOTIFY draftNewChanged)
    Q_PROPERTY(bool selectedReadable READ selectedReadable NOTIFY draftChanged)
    Q_PROPERTY(qint64 draftUpdatedAt READ draftUpdatedAt NOTIFY draftChanged)
    Q_PROPERTY(int draftRevision READ draftRevision NOTIFY draftRevisionChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    Q_PROPERTY(qint64 lastSync READ lastSync NOTIFY lastSyncChanged)
    Q_PROPERTY(bool attachments READ attachments NOTIFY attachmentsChanged)
    Q_PROPERTY(int attachmentRevision READ attachmentRevision NOTIFY attachmentRevisionChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QString state() const { return m_state; }
    bool reconnecting() const { return m_state == QStringLiteral("reconnect"); }
    bool busy() const { return m_busy; }
    bool saving() const { return m_saving; }
    bool offline() const { return m_offline; }
    bool tokenRejected() const { return m_tokenRejected; }
    QString error() const { return m_error; }
    QString notice() const { return m_notice; }
    QString server() const { return m_url; }
    QString token() const { return m_token; }
    QString account() const { return m_account; }
    bool canWrite() const { return m_canWrite; }
    QString search() const { return m_search; }
    QString filter() const { return m_filter; }
    QVariantList notes() const;
    // Every label used by a note that isn't in the trash, with how many notes
    // carry it. Case is folded so "Travel" and "travel" make one hashtag.
    QVariantList hashtags() const;
    int count() const;
    // Every note in the trash, whatever the search or the current filter.
    int trashCount() const;
    QString selectedId() const { return m_selectedId; }
    bool hasSelection() const { return !m_selectedId.isEmpty(); }
    QString draftTitle() const;
    QString draftBody() const;
    QString draftLabels() const;
    QString draftColor() const;
    bool draftPinned() const;
    bool draftArchived() const;
    bool draftTrashed() const;
    bool draftNew() const { return m_newNote; }
    bool selectedReadable() const;
    qint64 draftUpdatedAt() const;
    int draftRevision() const { return m_revision; }
    bool dirty() const { return m_dirty; }
    qint64 lastSync() const { return m_lastSync; }
    bool attachments() const { return m_attachments; }
    int attachmentRevision() const { return m_attachmentRevision; }

    Q_INVOKABLE void connectServer(const QString &url, const QString &token);
    Q_INVOKABLE void unlock(const QString &passphrase);
    Q_INVOKABLE void unlockWithRecoveryCode(const QString &code);
    // Re-authenticate after a lost connection without discarding the draft.
    Q_INVOKABLE void reconnect(const QString &passphrase);
    Q_INVOKABLE void reconnectWithRecoveryCode(const QString &code);
    // A rejected token can't be fixed with the passphrase; ask for a new one
    // while keeping the decrypted draft in memory.
    Q_INVOKABLE void reconnectWithToken(const QString &token);
    // Stay in the editor with the draft when the passphrase prompt is shown
    // and the server is unreachable; the next save asks again.
    Q_INVOKABLE void stayOffline();
    Q_INVOKABLE void lock();
    Q_INVOKABLE void changeServer();
    Q_INVOKABLE void refresh();

    Q_INVOKABLE void setSearch(const QString &text);
    Q_INVOKABLE void setFilter(const QString &filter);
    Q_INVOKABLE void selectNote(const QString &id);
    Q_INVOKABLE void newNote();
    Q_INVOKABLE void saveDraft();
    Q_INVOKABLE void saveDraftThenSelect(const QString &id);
    Q_INVOKABLE void discardDraft();
    Q_INVOKABLE void setDraftTitle(const QString &text);
    Q_INVOKABLE void setDraftBody(const QString &text);
    Q_INVOKABLE void setDraftLabels(const QString &text);
    Q_INVOKABLE void setDraftColor(const QString &color);
    Q_INVOKABLE void togglePinned();
    Q_INVOKABLE void toggleArchived();
    Q_INVOKABLE void trashSelected();
    Q_INVOKABLE void restoreSelected();
    Q_INVOKABLE void deleteSelected();
    Q_INVOKABLE void emptyTrash();
    Q_INVOKABLE void shareSelected();
    Q_INVOKABLE void attachFile(const QUrl &file);
    Q_INVOKABLE void resolveConflict(const QString &choice);
    Q_INVOKABLE void dismissError() { setError(QString()); }
    Q_INVOKABLE QString renderMarkdown(const QString &markdown, const QString &linkColor) const;

    // Decrypted images for the preview, served by the app's image provider.
    QImage attachmentImage(const QString &id) const;

    // Used by the screenshot harness only; the app never calls it.
    Q_INVOKABLE void seedDemo();

signals:
    void stateChanged();
    void busyChanged();
    void savingChanged();
    void offlineChanged();
    void tokenRejectedChanged();
    void errorChanged();
    void noticeChanged();
    void serverChanged();
    void tokenChanged();
    void accountChanged();
    void canWriteChanged();
    void searchChanged();
    void filterChanged();
    void notesChanged();
    void selectionChanged();
    void draftChanged();
    void draftRevisionChanged();
    void dirtyChanged();
    void lastSyncChanged();
    void attachmentsChanged();
    void attachmentRevisionChanged();
    void attachmentUploaded(const QString &markdown);
    void draftNewChanged();
    void shareReady(const QString &url);
    void shareUnavailable(const QString &reason);

    void conflictRaised(const QString &mineTitle, const QString &mineBody,
                        const QString &theirsTitle, const QString &theirsBody);

private:
    struct Note {
        QString id;
        QString title;
        QString body;
        QString color = QStringLiteral("default");
        QStringList labels;
        bool pinned = false;
        bool archived = false;
        qint64 trashedAt = 0;
        qint64 position = 0;
        int version = 0;
        qint64 createdAt = 0;
        qint64 updatedAt = 0;
        bool decrypted = true;
        QString ciphertext;
        QString iv;
    };

    struct UnlockResult {
        bool ok = false;
        QByteArray dek;
        QString error;
    };

    // config
    QString configPath() const;
    void loadConfig();
    void deleteConfig();

    void setState(const QString &state);
    void setBusy(bool busy);
    void setSaving(bool saving);
    void setOffline(bool offline);
    void setTokenRejected(bool rejected);
    void setError(const QString &error);
    void setNotice(const QString &notice);
    void setDirty(bool dirty);

    // server notes <-> local notes
    Note fromServer(const QJsonObject &object) const;
    bool decrypt(Note &note) const;
    QVariantMap row(const Note &note) const;
    QStringList visibleIds() const;
    bool matchesFilter(const Note &note) const;
    bool matchesSearch(const Note &note) const;
    QString excerpt(const QString &body) const;

    // selection and drafts
    void loadDraft(const Note &note);
    void clearSelection();
    void removeEmptyNewNote();
    void selectFirstVisible();
    void ensureSelectionInFilter();
    void setNewNote(bool value);

    // connection / unlock
    void maybeFinishConnection();
    void startUnlock(const QJsonObject &vault, const QString &secret, bool recovery,
                     bool reconnect = false);
    void abandonUnlock();
    void requireReconnect(const QString &message);

    // saving
    void saveNow(bool explicitSave = true);
    void sendDraft(int baseVersion);
    void retrySave(const QString &id, const QJsonObject &current);
    void showConflict(const Note &mine, const Note &theirs);
    bool mergeRemote(const Note &theirs);
    void finishSaved(const QString &id, const QJsonObject &serverNote);
    void onSaveConflict(const QString &id, const QJsonObject &current);
    void onSaveFailed(const QString &id, const QString &message, int status);
    void applyMergeAndSend(const Note &content, const Note &theirs);
    void deleteNextTrashed();

    // attachments
    void onBlobUploaded(const QString &id);
    void onBlobUploadFailed(const QString &id, const QString &message);
    void onBlobDownloaded(const QString &id, const QByteArray &data);
    void requestAttachmentPreviews();
    void clearAttachmentCache();

    // shared links
    void onShareCreated(const QString &id);
    void onShareFailed(const QString &message);

    Api *m_api = nullptr;
    QTimer *m_refreshTimer = nullptr;
    QTimer *m_noticeTimer = nullptr;
    QFutureWatcher<UnlockResult> *m_unlockWatcher = nullptr;
    QByteArray m_dek;
    QJsonObject m_vault;

    QString m_state = QStringLiteral("setup");
    bool m_busy = false;
    bool m_saving = false;
    bool m_offline = false;
    bool m_tokenRejected = false;
    bool m_reconnectingToken = false;
    QString m_error, m_notice;
    QString m_url, m_token;
    QString m_pendingUrl, m_pendingToken;
    QString m_account;
    bool m_canWrite = true;
    bool m_attachments = false;
    bool m_gotMe = false, m_gotVault = false;
    bool m_hasVault = false;

    QHash<QString, Note> m_notes;
    QString m_search;
    QString m_filter = QStringLiteral("notes");
    QString m_selectedId;
    Note m_base;
    QString m_labelsText;
    bool m_dirty = false;
    bool m_newNote = false;
    int m_revision = 0;
    qint64 m_lastSync = 0;
    bool m_refreshing = false;
    // A draft survived a lost connection; save it as soon as the refresh
    // after re-authentication comes back.
    bool m_retryAfterReconnect = false;

    QString m_savingId;
    Note m_savingSnapshot;
    int m_savingBaseVersion = 0;

    QString m_pendingSelect;
    int m_retriedSave = 0;
    bool m_mergedSave = false;
    bool m_recreated = false;
    Note m_conflictMine, m_conflictTheirs;

    bool m_demo = false;
    bool m_deleting = false;
    // Emptying the trash deletes one note per request, so the queue and the
    // in-progress flag outlive each reply.
    bool m_emptyingTrash = false;
    QStringList m_emptyTrashQueue;
    // Notes deleted in this session, so a refresh that was already in flight
    // can't bring them back.
    QSet<QString> m_deletedIds;

    // The key of the share being uploaded; it never leaves this process.
    QString m_shareId;
    QString m_shareKey;

    struct PendingAttachment {
        QString markdown;
        QString name;
        QString noteId;
    };
    QHash<QString, PendingAttachment> m_uploads;
    QHash<QString, QImage> m_images;
    QSet<QString> m_imageRequests;
    int m_attachmentRevision = 0;
};
