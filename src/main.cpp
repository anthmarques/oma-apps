// oma-apps — Manage installed applications and system packages on Omarchy.

#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#include "cli/cli_parser.h"
#include "cli/cli_runner.h"
#include "controllers/app_controller.h"
#include "infra/desktop_app_launcher.h"
#include "infra/omarchy_terminal_launcher.h"
#include "infra/package_system_watcher.h"
#include "infra/pkexec_privilege_runner.h"
#include "infra/qt_process_runner.h"
#include "omarchy/theme.h"
#include "omarchy/translator.h"
#include "services/application_discovery_service.h"
#include "services/package_catalog_service.h"
#include "services/package_mutation_service.h"
#include "services/removal_analyzer_service.h"
#include "services/update_check_service.h"
#include "services/webapp_mutation_service.h"

#ifndef OMA_APPS_VERSION
#define OMA_APPS_VERSION "0.1.0"
#endif

namespace {

int runCli(int argc, char *argv[], const oma::cli::CliOptions &options) {
    // Use QCoreApplication so headless commands never require a display server.
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("oma-apps"));
    app.setApplicationVersion(QStringLiteral(OMA_APPS_VERSION));

    oma::infra::QtProcessRunner processRunner;
    oma::services::PackageCatalogService packageCatalog(processRunner);
    oma::services::ApplicationDiscoveryService appDiscovery(packageCatalog);
    oma::services::UpdateCheckService updateCheck(processRunner);
    oma::services::RemovalAnalyzerService removalAnalyzer(processRunner);
    oma::cli::CliRunner runner(packageCatalog, appDiscovery, updateCheck, removalAnalyzer);

    const oma::cli::CliOutput output = runner.execute(options, QStringLiteral(OMA_APPS_VERSION));
    if (!output.stdoutText.isEmpty()) {
        QTextStream out(stdout);
        out << output.stdoutText;
        out.flush();
    }
    if (!output.stderrText.isEmpty()) {
        QTextStream err(stderr);
        err << output.stderrText;
        err.flush();
    }
    return output.exitCode;
}

int runGui(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("oma-apps"));
    app.setApplicationVersion(QStringLiteral(OMA_APPS_VERSION));

    // Matches the window to oma-apps.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName(QStringLiteral("oma-apps"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("oma-apps"), QIcon(QStringLiteral(":/oma-apps.svg"))));

    QQuickStyle::setStyle(QStringLiteral("Material"));

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;

    // Composition root: wire infrastructure ports, domain services, and controller.
    oma::infra::QtProcessRunner processRunner;
    oma::infra::PkexecPrivilegeRunner privilegeRunner(processRunner);
    oma::infra::OmarchyTerminalLauncher terminalLauncher;
    oma::infra::DesktopAppLauncher appLauncher;
    oma::infra::PackageSystemWatcher systemWatcher;

    oma::services::PackageCatalogService packageCatalog(processRunner);
    oma::services::ApplicationDiscoveryService appDiscovery(packageCatalog);
    oma::services::UpdateCheckService updateCheck(processRunner);
    oma::services::RemovalAnalyzerService removalAnalyzer(processRunner);
    oma::services::PackageMutationService packageMutation(privilegeRunner, processRunner, terminalLauncher);
    oma::services::WebAppMutationService webAppMutation(processRunner);

    oma::AppController controller({
        .packageCatalog = &packageCatalog,
        .appDiscovery = &appDiscovery,
        .updateCheck = &updateCheck,
        .removalAnalyzer = &removalAnalyzer,
        .packageMutation = &packageMutation,
        .webAppMutation = &webAppMutation,
        .watcher = &systemWatcher,
        .appLauncher = &appLauncher,
    });

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    // Load installed apps & packages asynchronously so the window opens immediately.
    QTimer::singleShot(0, &controller, &oma::AppController::refreshCatalog);

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split(QLatin1Char('x'));
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            window && size.size() == 2) {
            window->resize(size[0].toInt(), size[1].toInt());
        }
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(QLatin1Char(' '), Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
            ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS")
            : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst())) {
                window->grabWindow().save(shot);
            }
            QCoreApplication::quit();
        });
    }

    return app.exec();
}

} // namespace

int main(int argc, char *argv[]) {
    const oma::cli::CliOptions options = oma::cli::CliParser::parseArgv(argc, argv);
    if (options.command != oma::cli::CliCommand::LaunchGui) {
        return runCli(argc, argv, options);
    }
    return runGui(argc, argv);
}
