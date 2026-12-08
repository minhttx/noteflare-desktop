#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Follows the Omarchy theme live: the full surface palette and the eight note
// colours from colors.toml, a readable colour to put on the accent, and
// Hyprland's window rounding as radius. Without Omarchy it falls back to the
// quiet dark palette the app shipped with.
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString accent READ accent NOTIFY changed)
    Q_PROPERTY(QString accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QString background READ background NOTIFY changed)
    Q_PROPERTY(QString panel READ panel NOTIFY changed)
    Q_PROPERTY(QString raised READ raised NOTIFY changed)
    Q_PROPERTY(QString hover READ hover NOTIFY changed)
    Q_PROPERTY(QString border READ border NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString muted READ muted NOTIFY changed)
    Q_PROPERTY(QString faint READ faint NOTIFY changed)
    Q_PROPERTY(QString danger READ danger NOTIFY changed)
    Q_PROPERTY(QString dangerBackground READ dangerBackground NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(int radius READ radius NOTIFY changed)

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr, const QString &hyprctl = {});
    ~Theme() override;

    QString accent() const { return m_accent; }
    QString accentForeground() const;
    QString background() const { return m_background; }
    QString panel() const { return m_panel; }
    QString raised() const { return m_raised; }
    QString hover() const { return m_hover; }
    QString border() const { return m_border; }
    QString text() const { return m_text; }
    QString muted() const { return m_muted; }
    QString faint() const { return m_faint; }
    QString danger() const { return m_danger; }
    QString dangerBackground() const { return m_dangerBackground; }
    bool light() const { return m_light; }
    int radius() const { return m_radius; }

    // Note colours keep their names on the server; only their local shade
    // follows the desktop's palette.
    Q_INVOKABLE QString noteColor(const QString &name) const;
    // Builds a solid surface from two palette entries, so tinted tiles work in
    // both light and dark themes instead of relying on alpha over a dark base.
    Q_INVOKABLE QString mix(const QString &from, const QString &to, qreal amount) const;

signals:
    void changed();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    QString m_accent = "#FFD60A";
    QString m_background = "#141416";
    QString m_panel = "#1a1a1d";
    QString m_raised = "#232327";
    QString m_hover = "#2a2a2f";
    QString m_border = "#303036";
    QString m_text = "#e8e8e4";
    QString m_muted = "#96968f";
    QString m_faint = "#6f6f6a";
    QString m_danger = "#e0857c";
    QString m_dangerBackground = "#382222";
    QHash<QString, QString> m_notes;
    bool m_light = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll, m_roundingTimeout;
};
