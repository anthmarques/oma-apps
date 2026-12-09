#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "fakes/fake_privilege_runner.h"
#include "fakes/fake_process_runner.h"
#include "fakes/fake_terminal_launcher.h"
#include "infra/pkexec_privilege_runner.h"
#include "services/package_mutation_service.h"

class PackageMutationTests : public QObject {
    Q_OBJECT

private slots:
    void removesPackageAndStreamsOutput() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        priv.setNextOutput({
            .started = true,
            .exitCode = 0,
            .standardOutput = QStringLiteral("removing btop...\n"),
        });

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        QString streamed;
        const auto result = service.removePackage(QStringLiteral("btop"), [&](const QString &chunk) { streamed += chunk; });

        QVERIFY(result.succeeded());
        QCOMPARE(result.exitCode, 0);
        QCOMPARE(streamed, QStringLiteral("removing btop...\n"));
        QCOMPARE(priv.recordedRequests().size(), 1);
        QCOMPARE(priv.recordedRequests()[0].program, QStringLiteral("pacman"));
        QCOMPARE(priv.recordedRequests()[0].arguments,
                 (QStringList{QStringLiteral("-Rns"), QStringLiteral("--noconfirm"), QStringLiteral("btop")}));
        QVERIFY(!service.isBusy());
    }

    void mapsPolkitCancellationExitCode126() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        priv.setNextOutput({
            .started = true,
            .exitCode = 126,
            .standardError = QStringLiteral("Error executing command as another user: Request dismissed\n"),
        });

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        const auto result = service.removePackage(QStringLiteral("btop"));

        QCOMPARE(result.status, oma::domain::OperationStatus::Cancelled);
        QVERIFY(!result.requiresTerminalFallback);
    }

    void rejectsRemovalWhenPacmanDatabaseIsLocked() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;
        const QString lockPath = lockDir.filePath(QStringLiteral("db.lck"));
        QFile lockFile(lockPath);
        QVERIFY(lockFile.open(QIODevice::WriteOnly));
        lockFile.close();

        oma::services::PackageMutationService service(priv, proc, term, lockPath);
        const auto result = service.removePackage(QStringLiteral("btop"));

        QCOMPARE(result.status, oma::domain::OperationStatus::Failed);
        QVERIFY(result.errorSummary.contains(QStringLiteral("locked")));
        QVERIFY(priv.recordedRequests().isEmpty());
    }

    void detectsConflictAndRequestsTerminalFallback() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        priv.setNextOutput({
            .started = true,
            .exitCode = 1,
            .standardError = QStringLiteral(
                "error: failed to commit transaction (conflicting files)\n"
                "foo: /usr/bin/foo exists in filesystem\n"),
        });

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        const auto result = service.updateSystemAndAur();

        QCOMPARE(result.status, oma::domain::OperationStatus::Failed);
        QVERIFY(result.requiresTerminalFallback);
        // Official failure must not proceed to AUR step.
        QVERIFY(proc.recordedRequests().isEmpty());
    }

    void rejectsConcurrentMutations() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        oma::domain::OperationResult nestedResult;
        bool sawBusy = false;

        priv.setHandler([&](const oma::infra::PrivilegedRequest &, oma::infra::IProcessRunner::OutputCallback) {
            sawBusy = service.isBusy();
            nestedResult = service.updateSystemAndAur();
            return oma::infra::ProcessOutput{.started = true, .exitCode = 0};
        });

        const auto outerResult = service.removePackage(QStringLiteral("btop"));
        QVERIFY(sawBusy);
        QVERIFY(outerResult.succeeded());
        QCOMPARE(nestedResult.status, oma::domain::OperationStatus::Failed);
        QVERIFY(nestedResult.errorSummary.contains(QStringLiteral("already running")));
        QVERIFY(!service.isBusy());
    }

    void runsOfficialSystemUpgradeThenAurUpgrade() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        priv.setNextOutput({
            .started = true,
            .exitCode = 0,
            .standardOutput = QStringLiteral(":: Synchronizing package databases...\n"),
        });
        proc.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qqm")},
                         {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("spotify\n")});
        proc.addResponse(QStringLiteral("yay"),
                         {QStringLiteral("-Sua"), QStringLiteral("--noconfirm"), QStringLiteral("--cleanafter")},
                         {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("AUR upgraded\n")});

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        const auto result = service.updateSystemAndAur();

        QVERIFY(result.succeeded());
        QCOMPARE(priv.recordedRequests().size(), 1);
        QCOMPARE(priv.recordedRequests()[0].arguments, (QStringList{QStringLiteral("-Syu"), QStringLiteral("--noconfirm")}));
        QCOMPARE(proc.countCalls(QStringLiteral("yay"), QStringLiteral("-Sua")), 1);

        // Verify GOROOT and GOBIN are explicitly unset (null QString) for yay.
        const auto &yayReq = proc.recordedRequests().constLast();
        QVERIFY(yayReq.environment.contains(QStringLiteral("GOROOT")));
        QVERIFY(yayReq.environment.value(QStringLiteral("GOROOT")).isNull());
        QVERIFY(yayReq.environment.contains(QStringLiteral("GOBIN")));
        QVERIFY(yayReq.environment.value(QStringLiteral("GOBIN")).isNull());
    }

    void skipsAurWhenNoForeignPackagesExist() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        priv.setNextOutput({.started = true, .exitCode = 0});
        proc.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qqm")}, {.started = true, .exitCode = 1});

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        const auto result = service.updateSystemAndAur();

        QVERIFY(result.succeeded());
        QCOMPARE(proc.countCalls(QStringLiteral("yay")), 0);
    }

    void opensTerminalFallbackSafely() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        QString err;
        QVERIFY(service.openTerminalFallbackForUpdate(&err));
        QVERIFY(service.openTerminalFallbackForRemoval(QStringLiteral("firefox"), &err));
        QCOMPARE(term.launchedCommands().size(), 2);
        QVERIFY(term.launchedCommands()[0].contains(QStringLiteral("sudo pacman -Syu")));
        QCOMPARE(term.launchedCommands()[1], QStringLiteral("sudo pacman -Rns firefox"));

        // Rejects shell-injection or option-injection package names.
        QVERIFY(!service.openTerminalFallbackForRemoval(QStringLiteral("foo; rm -rf /"), &err));
        QCOMPARE(term.launchedCommands().size(), 2);

        QVERIFY(service.openTerminalFallbackForAurUpdate(QStringLiteral("antigravity-ide"), &err));
        QCOMPARE(term.launchedCommands().constLast(), QStringLiteral("yay -S --aur --cleanafter antigravity-ide"));
    }

    void updatesSingleAurPackageAndSetsFallbackOnFailure() {
        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeProcessRunner proc;
        oma::testing::FakeTerminalLauncher term;
        QTemporaryDir lockDir;

        proc.addResponse(
            QStringLiteral("yay"),
            {QStringLiteral("-S"), QStringLiteral("--aur"), QStringLiteral("--noconfirm"),
             QStringLiteral("--cleanafter"), QStringLiteral("antigravity-ide")},
            {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("updated antigravity-ide\n")});

        oma::services::PackageMutationService service(priv, proc, term, lockDir.filePath(QStringLiteral("db.lck")));
        const auto okRes = service.updateAurPackage(QStringLiteral("antigravity-ide"));
        QVERIFY(okRes.succeeded());
        QCOMPARE(proc.countCalls(QStringLiteral("yay"), QStringLiteral("-S")), 1);
        QVERIFY(proc.recordedRequests().constLast().environment.value(QStringLiteral("GOROOT")).isNull());

        oma::testing::FakeProcessRunner failProc;
        failProc.addResponse(
            QStringLiteral("yay"),
            {QStringLiteral("-S"), QStringLiteral("--aur"), QStringLiteral("--noconfirm"),
             QStringLiteral("--cleanafter"), QStringLiteral("antigravity-ide")},
            {.started = true, .exitCode = 1, .standardError = QStringLiteral("sudo: a terminal is required")});
        oma::services::PackageMutationService failService(priv, failProc, term, lockDir.filePath(QStringLiteral("db.lck")));
        const auto failRes = failService.updateAurPackage(QStringLiteral("antigravity-ide"));
        QCOMPARE(failRes.status, oma::domain::OperationStatus::Failed);
        QVERIFY(failRes.requiresTerminalFallback);
    }

    void pkexecRunnerWrapsCommandThroughProcessRunner() {
        oma::testing::FakeProcessRunner proc;
        proc.setCommandExists(QStringLiteral("pkexec"), true);
        proc.addResponse(QStringLiteral("pkexec"),
                         {QStringLiteral("pacman"), QStringLiteral("-Rns"), QStringLiteral("--noconfirm"),
                          QStringLiteral("btop")},
                         {.started = true, .exitCode = 0});

        oma::infra::PkexecPrivilegeRunner pkexec(proc);
        QVERIFY(pkexec.isAvailable());
        const auto out = pkexec.runPrivileged({
            .program = QStringLiteral("pacman"),
            .arguments = {QStringLiteral("-Rns"), QStringLiteral("--noconfirm"), QStringLiteral("btop")},
        });
        QVERIFY(out.started);
        QCOMPARE(out.exitCode, 0);
    }
};

QTEST_MAIN(PackageMutationTests)
#include "test_package_mutation.moc"
