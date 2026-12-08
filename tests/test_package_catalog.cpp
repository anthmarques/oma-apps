#include <QFile>
#include <QtTest>

#include "fakes/fake_process_runner.h"
#include "services/package_catalog_service.h"

namespace {

QString readFixture(const QString &relativePath) {
    QFile file(QFINDTESTDATA(relativePath.toUtf8().constData()));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace

class PackageCatalogTests : public QObject {
    Q_OBJECT

private slots:
    void parsesSizeUnits() {
        QCOMPARE(oma::services::PackageCatalogService::parseSizeBytes(QStringLiteral("512 B")), 512);
        QCOMPARE(oma::services::PackageCatalogService::parseSizeBytes(QStringLiteral("512.00 KiB")), 512 * 1024);
        QCOMPARE(oma::services::PackageCatalogService::parseSizeBytes(QStringLiteral("1.00 MiB")), 1024 * 1024);
        QCOMPARE(oma::services::PackageCatalogService::parseSizeBytes(QStringLiteral("1.50 GiB")),
                 static_cast<qint64>(1.5 * 1024 * 1024 * 1024));
        QCOMPARE(oma::services::PackageCatalogService::parseSizeBytes(QStringLiteral("invalid")), 0);
    }

    void parsesInstallDates() {
        const QDateTime singleDigit = oma::services::PackageCatalogService::parseInstallDate(
            QStringLiteral("Thu Nov  5 04:44:39 2026"));
        QVERIFY(singleDigit.isValid());
        QCOMPARE(singleDigit.date(), QDate(2026, 11, 5));
        QCOMPARE(singleDigit.time(), QTime(4, 44, 39));

        const QDateTime doubleDigit = oma::services::PackageCatalogService::parseInstallDate(
            QStringLiteral("Sat Nov 14 18:22:05 2026"));
        QVERIFY(doubleDigit.isValid());
        QCOMPARE(doubleDigit.date(), QDate(2026, 11, 14));
    }

    void parsesMultiLinePacmanQiFixture() {
        const QString content = readFixture(QStringLiteral("fixtures/pacman_qi_sample.txt"));
        QVERIFY(!content.isEmpty());

        const auto packages = oma::services::PackageCatalogService::parsePacmanQi(content);
        QCOMPARE(packages.size(), 4);

        const auto &firefox = packages[0];
        QCOMPARE(firefox.name, QStringLiteral("firefox"));
        QCOMPARE(firefox.version, QStringLiteral("134.0-1"));
        QCOMPARE(firefox.installReason, oma::domain::InstallReason::Explicit);
        QVERIFY(firefox.requiredBy.isEmpty());
        QVERIFY(firefox.installedBytes > 240LL * 1024 * 1024);

        const auto &bash = packages[1];
        QCOMPARE(bash.name, QStringLiteral("bash"));
        QCOMPARE(bash.installReason, oma::domain::InstallReason::Dependency);
        QCOMPARE(bash.requiredBy, (QStringList{QStringLiteral("base"), QStringLiteral("pacman"),
                                               QStringLiteral("systemd"), QStringLiteral("xz"), QStringLiteral("zlib")}));
        QCOMPARE(bash.optionalFor, (QStringList{QStringLiteral("openssh"), QStringLiteral("tzdata")}));

        const auto &orphan = packages[3];
        QCOMPARE(orphan.name, QStringLiteral("liborphan"));
        QVERIFY(orphan.url.isEmpty());
    }

    void loadsCatalogAndClassifiesAurAndOrphans() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qi")},
                           {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/pacman_qi_sample.txt"))});
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qqm")},
                           {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("spotify\n")});
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qdtq")},
                           {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("liborphan\n")});

        oma::services::PackageCatalogService service(runner);
        const auto result = service.loadInstalledPackages();

        QVERIFY2(result.ok(), qPrintable(result.error));
        QCOMPARE(result.packages.size(), 4);
        // Sorted case-insensitively by package name: bash, firefox, liborphan, spotify.
        QCOMPARE(result.packages[0].name, QStringLiteral("bash"));
        QCOMPARE(result.packages[0].repository, oma::domain::PackageRepoKind::Official);
        QVERIFY(!result.packages[0].isOrphan);

        QCOMPARE(result.packages[2].name, QStringLiteral("liborphan"));
        QVERIFY(result.packages[2].isOrphan);

        QCOMPARE(result.packages[3].name, QStringLiteral("spotify"));
        QCOMPARE(result.packages[3].repository, oma::domain::PackageRepoKind::Aur);
        QVERIFY(!result.packages[3].isOrphan);
    }

    void handlesEmptyAurAndOrphanExitCodeOne() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qi")},
                           {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/pacman_qi_sample.txt"))});
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qqm")},
                           {.started = true, .exitCode = 1, .standardOutput = QString()});
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qdtq")},
                           {.started = true, .exitCode = 1, .standardOutput = QString()});

        oma::services::PackageCatalogService service(runner);
        const auto result = service.loadInstalledPackages();
        QVERIFY(result.ok());
        QCOMPARE(result.packages.size(), 4);
        for (const auto &pkg : result.packages) {
            QCOMPARE(pkg.repository, oma::domain::PackageRepoKind::Official);
            QVERIFY(!pkg.isOrphan);
        }
    }

    void reportsPacmanFailure() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qi")},
                           {.started = false, .exitCode = -1, .spawnError = QStringLiteral("No such file or directory")});

        oma::services::PackageCatalogService service(runner);
        const auto result = service.loadInstalledPackages();
        QVERIFY(!result.ok());
        QVERIFY(result.error.contains(QStringLiteral("No such file")));
    }

    void resolvesFileOwnersInSingleBatchIncludingMixedUnownedPaths() {
        oma::testing::FakeProcessRunner runner;
        const QStringList paths{
            QStringLiteral("/usr/share/applications/firefox.desktop"),
            QStringLiteral("/home/user/.local/share/applications/custom.desktop"),
            QStringLiteral("/usr/share/applications/spotify.desktop"),
        };

        runner.addMatcherResponse(
            [](const oma::infra::ProcessRequest &req) {
                return req.program == QStringLiteral("pacman") && !req.arguments.isEmpty()
                    && req.arguments[0] == QStringLiteral("-Qo");
            },
            {
                .started = true,
                .exitCode = 1, // Expected when at least one path is unowned.
                .standardOutput = QStringLiteral(
                    "/usr/share/applications/firefox.desktop is owned by firefox 134.0-1\n"
                    "/usr/share/applications/spotify.desktop is owned by spotify 1.2.50-1\n"),
                .standardError = QStringLiteral(
                    "error: No package owns /home/user/.local/share/applications/custom.desktop\n"),
            });

        oma::services::PackageCatalogService service(runner);
        const auto owners = service.resolveFileOwners(paths);

        QCOMPARE(runner.countCalls(QStringLiteral("pacman"), QStringLiteral("-Qo")), 1);
        QCOMPARE(owners.size(), 2);
        QCOMPARE(owners.value(QStringLiteral("/usr/share/applications/firefox.desktop")), QStringLiteral("firefox"));
        QCOMPARE(owners.value(QStringLiteral("/usr/share/applications/spotify.desktop")), QStringLiteral("spotify"));
        QVERIFY(!owners.contains(QStringLiteral("/home/user/.local/share/applications/custom.desktop")));

        // Empty list triggers zero pacman invocations.
        QVERIFY(service.resolveFileOwners({}).isEmpty());
        QCOMPARE(runner.countCalls(QStringLiteral("pacman"), QStringLiteral("-Qo")), 1);
    }
};

QTEST_MAIN(PackageCatalogTests)
#include "test_package_catalog.moc"
