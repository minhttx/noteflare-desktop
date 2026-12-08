#include "theme.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTextStream>
#include <cmath>

namespace {
const QString kDefaultAccent = QStringLiteral("#FFD60A");

struct Palette {
    QString accent;
    QString background;
    QString panel;
    QString raised;
    QString hover;
    QString border;
    QString text;
    QString muted;
    QString faint;
    QString danger;
    QString dangerBackground;
    QHash<QString, QString> notes;
    bool light = false;

    bool operator==(const Palette &other) const {
        return accent == other.accent && background == other.background
            && panel == other.panel && raised == other.raised && hover == other.hover
            && border == other.border && text == other.text && muted == other.muted
            && faint == other.faint && danger == other.danger
            && dangerBackground == other.dangerBackground && notes == other.notes
            && light == other.light;
    }
};

// A theme value can carry a trailing comment. Inside quotes the '#' belongs
// to the string; outside them it starts one -- except the leading '#' of a
// bare hex colour, which is the value itself.
QString parseValue(QString value) {
    value = value.trimmed();
    if (value.startsWith(QLatin1Char('"')) || value.startsWith(QLatin1Char('\''))) {
        const QChar quote = value.front();
        const int closing = value.indexOf(quote, 1);
        return closing > 0 ? value.mid(1, closing - 1) : value.mid(1);
    }
    const int comment =
        value.indexOf(QLatin1Char('#'), value.startsWith(QLatin1Char('#')) ? 1 : 0);
    if (comment >= 0)
        value = value.left(comment);
    return value.trimmed();
}

QHash<QString, QString> readColors(const QString &path) {
    QHash<QString, QString> colors;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return colors;

    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))
            || line.startsWith(QLatin1Char('[')))
            continue;
        const int equals = line.indexOf(QLatin1Char('='));
        if (equals <= 0)
            continue;
        const QString key = line.left(equals).trimmed();
        const QString value = parseValue(line.mid(equals + 1));
        if (!key.isEmpty() && !value.isEmpty())
            colors.insert(key, value);
    }
    return colors;
}

QString themeColor(const QHash<QString, QString> &colors, const QString &key) {
    const QColor color = QColor::fromString(colors.value(key));
    return color.isValid() ? color.name(QColor::HexRgb) : QString();
}

QString pick(const QHash<QString, QString> &colors, const QString &key,
             const QString &fallback) {
    const QString color = themeColor(colors, key);
    return color.isEmpty() ? fallback : color;
}

// Mixes two colours in sRGB; the palette only needs solid surfaces, so alpha
// is ignored.
QString blend(const QString &from, const QString &to, qreal amount) {
    QColor a = QColor::fromString(from);
    QColor b = QColor::fromString(to);
    if (!a.isValid())
        a = QColor(QStringLiteral("#141416"));
    if (!b.isValid())
        b = QColor(QStringLiteral("#e8e8e4"));
    const qreal t = qBound(0.0, amount, 1.0);
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t,
                            a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t)
        .name(QColor::HexRgb);
}

Palette paletteFrom(const QHash<QString, QString> &colors) {
    Palette palette;
    palette.accent = pick(colors, QStringLiteral("accent"), kDefaultAccent);
    palette.background = pick(colors, QStringLiteral("background"),
                              QStringLiteral("#141416"));
    const QString foreground = pick(colors, QStringLiteral("foreground"),
                                    QStringLiteral("#e8e8e4"));

    const QString mode = colors.value(QStringLiteral("mode")).trimmed().toLower();
    palette.light = mode.isEmpty()
        ? QColor::fromString(palette.background).lightnessF() > .5
        : mode == QStringLiteral("light");

    // colors.toml supplies the surfaces Omarchy's own programs use. In a light
    // theme the raised surfaces go towards white instead of "lighter_background",
    // which is a selection shade there.
    const QString selection = pick(colors, QStringLiteral("selection"),
                                   palette.light ? QStringLiteral("#c9cdd7")
                                                 : QStringLiteral("#303036"));
    palette.text = foreground;
    palette.border = selection;
    palette.hover = blend(palette.background, selection, palette.light ? .45 : .70);
    palette.panel = palette.light
        ? blend(palette.background, QStringLiteral("#ffffff"), .35)
        : pick(colors, QStringLiteral("dark_background"), QStringLiteral("#1a1a1d"));
    palette.raised = palette.light
        ? blend(palette.background, QStringLiteral("#ffffff"), .62)
        : pick(colors, QStringLiteral("lighter_background"), QStringLiteral("#232327"));

    palette.muted = pick(colors, QStringLiteral("muted"), QStringLiteral("#96968f"));
    palette.faint = blend(palette.muted, palette.background, .35);

    const QString red = pick(colors, QStringLiteral("red"), QStringLiteral("#e0857c"));
    palette.danger = palette.light ? blend(red, foreground, .40) : red;
    palette.dangerBackground = blend(palette.background, red, palette.light ? .16 : .22);

    // The eight note colours keep their names but borrow the desktop's hues, so
    // the tiles sit in the theme instead of on top of it.
    auto firstOf = [&colors](const QStringList &keys, const QString &fallback) {
        for (const QString &key : keys) {
            const QString color = themeColor(colors, key);
            if (!color.isEmpty())
                return color;
        }
        return fallback;
    };
    palette.notes.insert(QStringLiteral("default"),
                         firstOf({QStringLiteral("muted")}, QStringLiteral("#8a8a8e")));
    palette.notes.insert(QStringLiteral("sand"),
                         firstOf({QStringLiteral("yellow")}, QStringLiteral("#d8c39a")));
    palette.notes.insert(QStringLiteral("sage"),
                         firstOf({QStringLiteral("green")}, QStringLiteral("#9fc49a")));
    palette.notes.insert(QStringLiteral("sky"),
                         firstOf({QStringLiteral("cyan")}, QStringLiteral("#8fc3e8")));
    palette.notes.insert(QStringLiteral("lilac"),
                         firstOf({QStringLiteral("magenta")}, QStringLiteral("#c3a6e8")));
    palette.notes.insert(QStringLiteral("rose"),
                         firstOf({QStringLiteral("red")}, QStringLiteral("#e8a6b8")));
    palette.notes.insert(QStringLiteral("clay"),
                         firstOf({QStringLiteral("brown"), QStringLiteral("orange")},
                                 QStringLiteral("#d89a7a")));
    palette.notes.insert(QStringLiteral("slate"),
                         firstOf({QStringLiteral("blue")}, QStringLiteral("#9aa8bd")));
    return palette;
}
} // namespace

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + "/.local/state/omarchy/current" : directory) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable("hyprctl") : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput()).object().value("int");
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme() {
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding() {
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {"-j", "getoption", "decoration:rounding"});
    m_roundingTimeout.start();
}

QString Theme::noteColor(const QString &name) const {
    return m_notes.value(name, m_notes.value(QStringLiteral("default"),
                                             QStringLiteral("#8a8a8e")));
}

QString Theme::mix(const QString &from, const QString &to, qreal amount) const {
    return blend(from, to, amount);
}

// Black or white, whichever reads on the accent (WCAG relative luminance).
QString Theme::accentForeground() const {
    const QColor c = QColor::fromString(m_accent);
    auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    const double luminance = .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
    return luminance > .179 ? "black" : "white";
}

void Theme::reload() {
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != "/")
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor, QFileInfo(ancestor).absolutePath(), m_directory,
                           m_directory + "/theme", m_directory + "/theme/colors.toml"};
    candidates.removeDuplicates();
    for (const auto &path : candidates)
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);

    const Palette palette = paletteFrom(readColors(m_directory + "/theme/colors.toml"));
    const bool paletteChanged = !(palette == Palette{m_accent, m_background, m_panel, m_raised,
                                              m_hover, m_border, m_text, m_muted, m_faint,
                                              m_danger, m_dangerBackground, m_notes, m_light});
    m_accent = palette.accent;
    m_background = palette.background;
    m_panel = palette.panel;
    m_raised = palette.raised;
    m_hover = palette.hover;
    m_border = palette.border;
    m_text = palette.text;
    m_muted = palette.muted;
    m_faint = palette.faint;
    m_danger = palette.danger;
    m_dangerBackground = palette.dangerBackground;
    m_notes = palette.notes;
    m_light = palette.light;

    if (paletteChanged)
        emit changed();
}
