#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "fakes/fake_process_runner.h"
#include "services/webapp_mutation_service.h"

namespace {

bool touch(const QString &path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("x") == 1;
}

} // namespace

class WebAppMutationTests : public QObject {
    Q_OBJECT

private slots:
    void delegatesToOmarchyWebAppRemoveWhenAvailable() {
        oma::testing::FakeProcessRunner runner;
        runner.setCommandExists(QStringLiteral("omarchy-webapp-remove"), true);
        runner.addResponse(QStringLiteral("omarchy-webapp-remove"), {QStringLiteral("YouTube")},
                           {.started = true, .exitCode = 0});

        oma::services::WebAppMutationService service(runner);
        const oma::domain::InstalledApp webApp{
            .id = QStringLiteral("YouTube"),
            .name = QStringLiteral("YouTube"),
            .desktopFilePath = QStringLiteral("/home/user/.local/share/applications/YouTube.desktop"),
            .sourceKind = oma::domain::AppSourceKind::OmarchyWebApp,
        };

        const auto result = service.removeWebApp(webApp);
        QVERIFY(result.succeeded());
        QCOMPARE(runner.recordedRequests().size(), 1);
        QCOMPARE(runner.recordedRequests()[0].program, QStringLiteral("omarchy-webapp-remove"));
        QCOMPARE(runner.recordedRequests()[0].environment.value(QStringLiteral("OMARCHY_REMOVE_NOTIFY")),
                 QStringLiteral("false"));
    }

    void fallsBackToDirectFileAndIconCleanupWhenScriptMissing() {
        QTemporaryDir root;
        const QString desktopPath = root.filePath(QStringLiteral("applications/My App.desktop"));
        const QString iconDir = root.filePath(QStringLiteral("icons/hicolor/256x256/apps"));
        const QString oldIconDir = root.filePath(QStringLiteral("applications/icons"));
        const QString slugIcon = iconDir + QStringLiteral("/my-app.png");
        const QString oldIcon = oldIconDir + QStringLiteral("/My App.png");

        QVERIFY(touch(desktopPath));
        QVERIFY(touch(slugIcon));
        QVERIFY(touch(oldIcon));

        oma::testing::FakeProcessRunner runner;
        runner.setCommandExists(QStringLiteral("omarchy-webapp-remove"), false);
        runner.setCommandExists(QStringLiteral("update-desktop-database"), true);
        runner.addResponse(QStringLiteral("update-desktop-database"), {QFileInfo(desktopPath).absolutePath()},
                           {.started = true, .exitCode = 0});

        oma::services::WebAppMutationService service(runner, iconDir, oldIconDir);
        const oma::domain::InstalledApp webApp{
            .id = QStringLiteral("My App"),
            .name = QStringLiteral("My App"),
            .desktopFilePath = desktopPath,
            .sourceKind = oma::domain::AppSourceKind::OmarchyWebApp,
        };

        const auto result = service.removeWebApp(webApp);
        QVERIFY(result.succeeded());
        QVERIFY(!QFileInfo::exists(desktopPath));
        QVERIFY(!QFileInfo::exists(slugIcon));
        QVERIFY(!QFileInfo::exists(oldIcon));
        QCOMPARE(runner.countCalls(QStringLiteral("update-desktop-database")), 1);
    }

    void refusesToDeleteNonWebAppDesktopFiles() {
        QTemporaryDir root;
        const QString desktopPath = root.filePath(QStringLiteral("firefox.desktop"));
        QVERIFY(touch(desktopPath));

        oma::testing::FakeProcessRunner runner;
        oma::services::WebAppMutationService service(runner);

        const oma::domain::InstalledApp nativeApp{
            .name = QStringLiteral("Firefox"),
            .desktopFilePath = desktopPath,
            .sourceKind = oma::domain::AppSourceKind::NativePackage,
        };

        const auto result = service.removeWebApp(nativeApp);
        QCOMPARE(result.status, oma::domain::OperationStatus::Failed);
        QVERIFY(QFileInfo::exists(desktopPath));
        QVERIFY(runner.recordedRequests().isEmpty());
    }
};

QTEST_MAIN(WebAppMutationTests)
#include "test_webapp_mutation.moc"
