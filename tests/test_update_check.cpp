#include <QFile>
#include <QtTest>

#include "fakes/fake_process_runner.h"
#include "services/update_check_service.h"

namespace {

QString readFixture(const QString &relativePath) {
    QFile file(QFINDTESTDATA(relativePath.toUtf8().constData()));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace

class UpdateCheckTests : public QObject {
    Q_OBJECT

private slots:
    void parsesOfficialAndAurUpdatesWithColorNeverAndStripsAnsi() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                           {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/checkupdates_sample.txt"))});
        runner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--color"), QStringLiteral("never")},
                           {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("\x1B[1mspotify\x1B[0m 1.2.50-1 -> 1.2.52-1\nyay 12.4.0-1 -> 12.4.2-1\n")});

        oma::services::UpdateCheckService service(runner);
        const auto result = service.checkUpdates();

        QVERIFY(result.ok());
        QVERIFY(result.officialChecked);
        QVERIFY(result.aurChecked);
        QVERIFY(result.warnings.isEmpty());
        QCOMPARE(result.updates.size(), 4);

        // Sorted alphabetically: firefox, linux, spotify, yay.
        QCOMPARE(result.updates[0].packageName, QStringLiteral("firefox"));
        QCOMPARE(result.updates[0].currentVersion, QStringLiteral("134.0-1"));
        QCOMPARE(result.updates[0].targetVersion, QStringLiteral("134.0.1-1"));
        QCOMPARE(result.updates[0].source, oma::domain::UpdateSource::Official);

        QCOMPARE(result.updates[2].packageName, QStringLiteral("spotify"));
        QCOMPARE(result.updates[2].targetVersion, QStringLiteral("1.2.52-1"));
        QCOMPARE(result.updates[2].source, oma::domain::UpdateSource::Aur);
    }

    void handlesUpToDateExitCodes() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                           {.started = true, .exitCode = 2});
        runner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--color"), QStringLiteral("never")},
                           {.started = true, .exitCode = 1});

        oma::services::UpdateCheckService service(runner);
        const auto result = service.checkUpdates();

        QVERIFY(result.ok());
        QVERIFY(result.officialChecked);
        QVERIFY(result.aurChecked);
        QVERIFY(result.updates.isEmpty());
        QVERIFY(result.warnings.isEmpty());
    }

    void degradesGracefullyWhenYayIsMissingOrOffline() {
        {
            oma::testing::FakeProcessRunner runner;
            runner.setCommandExists(QStringLiteral("yay"), false);
            runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                               {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("linux 1-1 -> 2-1\n")});

            oma::services::UpdateCheckService service(runner);
            const auto result = service.checkUpdates();
            QVERIFY(result.ok());
            QVERIFY(result.officialChecked);
            QVERIFY(!result.aurChecked);
            QCOMPARE(result.updates.size(), 1);
            QCOMPARE(result.warnings.size(), 1);
        }

        {
            oma::testing::FakeProcessRunner runner;
            runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                               {.started = true, .exitCode = 2});
            runner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--color"), QStringLiteral("never")},
                               {.started = true, .exitCode = 1, .standardError = QStringLiteral("AUR unreachable")});

            oma::services::UpdateCheckService service(runner);
            const auto result = service.checkUpdates();
            QVERIFY(result.ok());
            QVERIFY(result.officialChecked);
            QVERIFY(!result.aurChecked);
            QCOMPARE(result.warnings.size(), 1);
            QVERIFY(result.warnings[0].contains(QStringLiteral("AUR unreachable")));
        }
    }

    void checksSingleAurPackageUpdateAndNotFound() {
        // Outdated AUR package
        {
            oma::testing::FakeProcessRunner runner;
            runner.setCommandExists(QStringLiteral("vercmp"), true);
            runner.addResponse(
                QStringLiteral("yay"),
                {QStringLiteral("-Si"), QStringLiteral("--aur"), QStringLiteral("--color"), QStringLiteral("never"),
                 QStringLiteral("antigravity-ide")},
                {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("Name : antigravity-ide\nVersion : 2.10.0-1\n")});
            runner.addResponse(QStringLiteral("vercmp"), {QStringLiteral("2.9.0-1"), QStringLiteral("2.10.0-1")},
                               {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("-1\n")});

            oma::services::UpdateCheckService service(runner);
            const auto res = service.checkSinglePackageUpdate({
                .name = QStringLiteral("antigravity-ide"),
                .version = QStringLiteral("2.9.0-1"),
                .repository = oma::domain::PackageRepoKind::Aur,
            });
            QCOMPARE(res.status, oma::domain::SingleUpdateStatus::UpdateAvailable);
            QCOMPARE(res.targetVersion, QStringLiteral("2.10.0-1"));
            QCOMPARE(res.source, oma::domain::UpdateSource::Aur);
        }

        // Local foreign package not indexed in AUR
        {
            oma::testing::FakeProcessRunner runner;
            runner.addResponse(
                QStringLiteral("yay"),
                {QStringLiteral("-Si"), QStringLiteral("--aur"), QStringLiteral("--color"), QStringLiteral("never"),
                 QStringLiteral("custom-local-pkg")},
                {.started = true, .exitCode = 1, .standardError = QStringLiteral(" -> No AUR package found for custom-local-pkg\nerror: package 'custom-local-pkg' was not found\n")});

            oma::services::UpdateCheckService service(runner);
            const auto res = service.checkSinglePackageUpdate({
                .name = QStringLiteral("custom-local-pkg"),
                .version = QStringLiteral("1.0.0-1"),
                .repository = oma::domain::PackageRepoKind::Aur,
            });
            QCOMPARE(res.status, oma::domain::SingleUpdateStatus::NotInRepository);
        }
    }

    void checksSingleOfficialPackageAndReturnsDiscoveredUpdates() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                           {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/checkupdates_sample.txt"))});

        oma::services::UpdateCheckService service(runner);
        QVector<oma::domain::UpdateCandidate> discovered;
        const auto res = service.checkSinglePackageUpdate(
            {
                .name = QStringLiteral("firefox"),
                .version = QStringLiteral("134.0-1"),
                .repository = oma::domain::PackageRepoKind::Official,
            },
            &discovered);

        QCOMPARE(res.status, oma::domain::SingleUpdateStatus::UpdateAvailable);
        QCOMPARE(res.targetVersion, QStringLiteral("134.0.1-1"));
        QCOMPARE(discovered.size(), 2);
    }

    void reportsMissingCheckupdatesAsError() {
        oma::testing::FakeProcessRunner runner;
        runner.setCommandExists(QStringLiteral("checkupdates"), false);
        runner.setCommandExists(QStringLiteral("yay"), false);

        oma::services::UpdateCheckService service(runner);
        const auto result = service.checkUpdates();
        QVERIFY(!result.ok());
        QVERIFY(result.error.contains(QStringLiteral("checkupdates")));
    }
};

QTEST_MAIN(UpdateCheckTests)
#include "test_update_check.moc"
