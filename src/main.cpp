// noteflare — a small NoteFlare client for Omarchy. Qt Quick UI, NoteFlare's
// encryption done on this machine, and nothing readable ever leaves it.

#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "attachmentprovider.h"
#include "backend.h"
#include "theme.h"
#include "translator.h"

// Qt takes its default font from the platform theme, and Omarchy's qtengine
// hands out "Adwaita Sans" rather than the font picked under Setup > Font.
// That pick is the family fontconfig resolves for "monospace" — the one the
// shell, the terminals and Omarchy's other apps read — so adopt the system's
// fixed font and let the notes and the chrome read like the rest of the
// desktop. Without a system pick Qt's own default stays.
static void adoptSystemFont() {
    const QFont system = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (!system.family().isEmpty())
        QGuiApplication::setFont(system);
}

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("noteflare");
    app.setApplicationDisplayName("NoteFlare");
    app.setOrganizationName("NoteFlare");

    adoptSystemFont();

    // Associates the window with noteflare.desktop so the compositor (Wayland
    // app_id = this name) and taskbars pick up the installed icon.
    app.setDesktopFileName("noteflare");
    app.setWindowIcon(QIcon::fromTheme("noteflare"));

    // The same themeable controls Omarchy's own apps use.
    QQuickStyle::setStyle("Material");

    // Installed before anything is translated; every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.addImageProvider("noteflare", new AttachmentImageProvider(&backend));

    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
