#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "fakes/fake_process_runner.h"
#include "services/application_discovery_service.h"
#include "services/package_catalog_service.h"

namespace {

bool writeText(const QString &path, const QString &text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    const QByteArray bytes = text.toUtf8();
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

} // namespace

class AppDiscoveryTests : public QObject {
    Q_OBJECT

private slots:
    void discoversNativeAurWebAppsAndRespectsXdgShadowing() {
        QTemporaryDir root;
        const QString userDir = root.filePath(QStringLiteral("user_apps"));
        const QString sysDir = root.filePath(QStringLiteral("sys_apps"));

        // System apps: firefox (native), spotify (AUR), hidden-app (will be hidden by user override).
        const QString firefoxPath = sysDir + QStringLiteral("/firefox.desktop");
        const QString spotifyPath = sysDir + QStringLiteral("/spotify.desktop");
        const QString hiddenSysPath = sysDir + QStringLiteral("/obsolete.desktop");
        QVERIFY(writeText(firefoxPath,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=Firefox\nExec=firefox %u\nIcon=firefox\n")));
        QVERIFY(writeText(spotifyPath,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=Spotify\nExec=spotify\nIcon=spotify\n")));
        QVERIFY(writeText(hiddenSysPath,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=Obsolete\nExec=obsolete\n")));

        // User dir: hides obsolete.desktop, adds a local unowned app, and adds a nested Omarchy web app.
        const QString hiddenUserPath = userDir + QStringLiteral("/obsolete.desktop");
        const QString localAppPath = userDir + QStringLiteral("/my-tool.desktop");
        const QString webAppPath = userDir + QStringLiteral("/nested/YouTube.desktop");
        QVERIFY(writeText(hiddenUserPath,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=Obsolete\nExec=obsolete\nHidden=true\n")));
        QVERIFY(writeText(localAppPath,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=My Local Tool\nExec=/opt/tool/run\n")));
        QVERIFY(writeText(
            webAppPath,
            QStringLiteral("[Desktop Entry]\nType=Application\nName=YouTube\nExec=omarchy-launch-webapp https://youtube.com\n")));

        oma::testing::FakeProcessRunner runner;
        runner.addMatcherResponse(
            [](const oma::infra::ProcessRequest &req) {
                return req.program == QStringLiteral("pacman") && !req.arguments.isEmpty()
                    && req.arguments[0] == QStringLiteral("-Qo");
            },
            {
                .started = true,
                .exitCode = 1,
                .standardOutput = firefoxPath + QStringLiteral(" is owned by firefox 134.0-1\n") + spotifyPath
                    + QStringLiteral(" is owned by spotify 1.2.50-1\n"),
                .standardError = QStringLiteral("error: No package owns ") + localAppPath + QStringLiteral("\n"),
            });

        const QVector<oma::domain::InstalledPackage> packages{
            {
                .name = QStringLiteral("firefox"),
                .version = QStringLiteral("134.0-1"),
                .repository = oma::domain::PackageRepoKind::Official,
                .installedBytes = 250LL * 1024 * 1024,
                .availableVersion = QStringLiteral("134.0.1-1"),
            },
            {
                .name = QStringLiteral("spotify"),
                .version = QStringLiteral("1.2.50-1"),
                .repository = oma::domain::PackageRepoKind::Aur,
                .installedBytes = 1000LL * 1024 * 1024,
            },
        };

        oma::services::PackageCatalogService catalog(runner);
        oma::services::ApplicationDiscoveryService discovery(catalog, {userDir, sysDir});
        const auto apps = discovery.discoverApplications(packages);

        // Exactly 1 batched `pacman -Qo` call, and the web app path was NOT queried.
        QCOMPARE(runner.countCalls(QStringLiteral("pacman"), QStringLiteral("-Qo")), 1);
        QVERIFY(!runner.recordedRequests().constFirst().arguments.contains(webAppPath));

        // 4 visible apps sorted alphabetically: Firefox, My Local Tool, Spotify, YouTube.
        QCOMPARE(apps.size(), 4);

        QCOMPARE(apps[0].name, QStringLiteral("Firefox"));
        QCOMPARE(apps[0].sourceKind, oma::domain::AppSourceKind::NativePackage);
        QCOMPARE(apps[0].owningPackage, QStringLiteral("firefox"));
        QCOMPARE(apps[0].version, QStringLiteral("134.0-1"));
        QCOMPARE(apps[0].installedBytes, 250LL * 1024 * 1024);
        QVERIFY(apps[0].hasUpdate());

        QCOMPARE(apps[1].name, QStringLiteral("My Local Tool"));
        QCOMPARE(apps[1].sourceKind, oma::domain::AppSourceKind::LocalDesktop);
        QVERIFY(apps[1].owningPackage.isEmpty());

        QCOMPARE(apps[2].name, QStringLiteral("Spotify"));
        QCOMPARE(apps[2].sourceKind, oma::domain::AppSourceKind::AurPackage);
        QCOMPARE(apps[2].owningPackage, QStringLiteral("spotify"));
        QCOMPARE(apps[2].version, QStringLiteral("1.2.50-1"));

        QCOMPARE(apps[3].name, QStringLiteral("YouTube"));
        QCOMPARE(apps[3].sourceKind, oma::domain::AppSourceKind::OmarchyWebApp);
        QVERIFY(apps[3].owningPackage.isEmpty());
    }
};

QTEST_MAIN(AppDiscoveryTests)
#include "test_app_discovery.moc"
