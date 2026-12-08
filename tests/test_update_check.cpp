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
    void parsesOfficialAndAurUpdates() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                           {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/checkupdates_sample.txt"))});
        runner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--nocolor")},
                           {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/yay_qua_sample.txt"))});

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
        QCOMPARE(result.updates[2].source, oma::domain::UpdateSource::Aur);
    }

    void handlesUpToDateExitCodes() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                           {.started = true, .exitCode = 2});
        runner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--nocolor")},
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
        // Missing yay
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

        // AUR unavailable / error
        {
            oma::testing::FakeProcessRunner runner;
            runner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                               {.started = true, .exitCode = 2});
            runner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--nocolor")},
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
