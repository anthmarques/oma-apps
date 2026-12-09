#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "fakes/fake_process_runner.h"
#include "services/removal_analyzer_service.h"

class RemovalAnalyzerTests : public QObject {
    Q_OBJECT

private slots:
    void buildsCascadeRemovalPlanWithAffectedAppsAndWarnings() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(
            QStringLiteral("pacman"),
            {QStringLiteral("-Rsp"), QStringLiteral("--print-format"), QStringLiteral("%n %s"),
             QStringLiteral("libreoffice-fresh")},
            {
                .started = true,
                .exitCode = 0,
                .standardOutput = QStringLiteral("libreoffice-fresh 400000000\nlibexttextcat 500000\n"),
            });

        const QVector<oma::domain::InstalledApp> apps{
            {.name = QStringLiteral("LibreOffice Writer"), .owningPackage = QStringLiteral("libreoffice-fresh")},
            {.name = QStringLiteral("LibreOffice Calc"), .owningPackage = QStringLiteral("libreoffice-fresh")},
            {.name = QStringLiteral("Firefox"), .owningPackage = QStringLiteral("firefox")},
        };

        oma::services::RemovalAnalyzerService analyzer(runner);
        const auto plan = analyzer.analyzePackageRemoval(QStringLiteral("libreoffice-fresh"), apps);

        QVERIFY(!plan.blocked);
        QCOMPARE(plan.targetKind, oma::domain::RemovalTargetKind::Package);
        QCOMPARE(plan.packagesToRemove,
                 (QStringList{QStringLiteral("libexttextcat"), QStringLiteral("libreoffice-fresh")}));
        QCOMPARE(plan.affectedApps,
                 (QStringList{QStringLiteral("LibreOffice Calc"), QStringLiteral("LibreOffice Writer")}));
        QCOMPARE(plan.reclaimedBytes, 400500000LL);
        QCOMPARE(plan.warnings.size(), 2);
    }

    void detectsBlockedReverseDependencies() {
        oma::testing::FakeProcessRunner runner;
        runner.addResponse(
            QStringLiteral("pacman"),
            {QStringLiteral("-Rsp"), QStringLiteral("--print-format"), QStringLiteral("%n %s"), QStringLiteral("bash")},
            {
                .started = true,
                .exitCode = 1,
                .standardError = QStringLiteral(
                    "error: failed to prepare transaction (could not satisfy dependencies)\n"
                    ":: removing bash breaks dependency 'bash' required by pacman\n"
                    ":: removing bash breaks dependency 'sh' required by base\n"
                    ":: removing bash breaks dependency 'bash' required by base\n"),
            });

        oma::services::RemovalAnalyzerService analyzer(runner);
        const auto plan = analyzer.analyzePackageRemoval(QStringLiteral("bash"));

        QVERIFY(plan.blocked);
        QCOMPARE(plan.reverseDependencies, (QStringList{QStringLiteral("base"), QStringLiteral("pacman")}));
        QVERIFY(plan.blockReason.contains(QStringLiteral("2")));
    }

    void rejectsInvalidPackageNamesWithoutCallingPacman() {
        oma::testing::FakeProcessRunner runner;
        oma::services::RemovalAnalyzerService analyzer(runner);

        const auto plan = analyzer.analyzePackageRemoval(QStringLiteral("--nodeps"));
        QVERIFY(plan.blocked);
        QVERIFY(runner.recordedRequests().isEmpty());
    }

    void analyzesWebAppRemovalWithoutRunningPacman() {
        QTemporaryDir dir;
        const QString desktopPath = dir.filePath(QStringLiteral("YouTube.desktop"));
        QFile f(desktopPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write("[Desktop Entry]\nName=YouTube\n"), 29);
        f.close();

        oma::testing::FakeProcessRunner runner;
        oma::services::RemovalAnalyzerService analyzer(runner);

        const oma::domain::InstalledApp webApp{
            .id = QStringLiteral("YouTube"),
            .name = QStringLiteral("YouTube"),
            .desktopFilePath = desktopPath,
            .sourceKind = oma::domain::AppSourceKind::OmarchyWebApp,
        };
        const auto plan = analyzer.analyzeWebAppRemoval(webApp);
        QVERIFY(!plan.blocked);
        QCOMPARE(plan.targetKind, oma::domain::RemovalTargetKind::WebApp);
        QCOMPARE(plan.affectedApps, (QStringList{QStringLiteral("YouTube")}));
        QCOMPARE(plan.reclaimedBytes, 29);
        QVERIFY(runner.recordedRequests().isEmpty());

        // Rejects non-webapp entries.
        const oma::domain::InstalledApp nativeApp{
            .name = QStringLiteral("Firefox"),
            .desktopFilePath = desktopPath,
            .sourceKind = oma::domain::AppSourceKind::NativePackage,
        };
        QVERIFY(analyzer.analyzeWebAppRemoval(nativeApp).blocked);
    }
};

QTEST_MAIN(RemovalAnalyzerTests)
#include "test_removal_analyzer.moc"
