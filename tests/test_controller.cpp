#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "controllers/app_controller.h"
#include "fakes/fake_app_launcher.h"
#include "fakes/fake_privilege_runner.h"
#include "fakes/fake_process_runner.h"
#include "fakes/fake_terminal_launcher.h"
#include "infra/i_filesystem_watcher.h"

namespace {

class FakeWatcher : public oma::infra::IFilesystemWatcher {
    Q_OBJECT
public:
    void start() override { started_ = true; }
    void stop() override { started_ = false; }
    void triggerPackagesChanged() { emit packagesChanged(); }
    bool started_ = false;
};

bool writeText(const QString &path, const QString &text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    const QByteArray bytes = text.toUtf8();
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QString readFixture(const QString &relativePath) {
    QFile file(QFINDTESTDATA(relativePath.toUtf8().constData()));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace

class ControllerTests : public QObject {
    Q_OBJECT

private slots:
    void refreshesChecksUpdatesRemovesAndHandlesTerminalFallback() {
        QTemporaryDir root;
        const QString appsDir = root.filePath(QStringLiteral("apps"));
        const QString firefoxDesktop = appsDir + QStringLiteral("/firefox.desktop");
        QVERIFY(writeText(firefoxDesktop,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=Firefox\nExec=firefox %u\n")));

        oma::testing::FakeProcessRunner proc;
        proc.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qi")},
                         {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/pacman_qi_sample.txt"))});
        proc.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qqm")},
                         {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("spotify\n")});
        proc.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qdtq")},
                         {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("liborphan\n")});
        proc.addMatcherResponse(
            [](const oma::infra::ProcessRequest &req) {
                return req.program == QStringLiteral("pacman") && !req.arguments.isEmpty()
                    && req.arguments[0] == QStringLiteral("-Qo");
            },
            {.started = true, .exitCode = 0, .standardOutput = firefoxDesktop + QStringLiteral(" is owned by firefox 134.0-1\n")});
        proc.addResponse(
            QStringLiteral("pacman"),
            {QStringLiteral("-Rsp"), QStringLiteral("--print-format"), QStringLiteral("%n %s"), QStringLiteral("firefox")},
            {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("firefox 257425408\n")});
        proc.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                         {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("firefox 134.0-1 -> 134.0.1-1\n")});
        proc.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--color"), QStringLiteral("never")},
                         {.started = true, .exitCode = 1});
        proc.addResponse(
            QStringLiteral("yay"),
            {QStringLiteral("-Si"), QStringLiteral("--aur"), QStringLiteral("--color"), QStringLiteral("never"),
             QStringLiteral("spotify")},
            {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("Name : spotify\nVersion : 1.2.52-1\n")});
        proc.setCommandExists(QStringLiteral("vercmp"), true);
        proc.addResponse(QStringLiteral("vercmp"), {QStringLiteral("1.2.50-1"), QStringLiteral("1.2.52-1")},
                         {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("-1\n")});
        proc.addResponse(
            QStringLiteral("yay"),
            {QStringLiteral("-S"), QStringLiteral("--aur"), QStringLiteral("--noconfirm"),
             QStringLiteral("--cleanafter"), QStringLiteral("spotify")},
            {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("spotify upgraded\n")});

        oma::testing::FakePrivilegeRunner priv;
        oma::testing::FakeTerminalLauncher term;
        oma::testing::FakeAppLauncher appLauncher;
        FakeWatcher watcher;

        oma::services::PackageCatalogService catalog(proc);
        oma::services::ApplicationDiscoveryService discovery(catalog, {appsDir});
        oma::services::UpdateCheckService updateCheck(proc);
        oma::services::RemovalAnalyzerService removalAnalyzer(proc);
        oma::services::PackageMutationService pkgMutation(priv, proc, term, root.filePath(QStringLiteral("db.lck")));
        oma::services::WebAppMutationService webMutation(proc);

        oma::AppController controller({
            .packageCatalog = &catalog,
            .appDiscovery = &discovery,
            .updateCheck = &updateCheck,
            .removalAnalyzer = &removalAnalyzer,
            .packageMutation = &pkgMutation,
            .webAppMutation = &webMutation,
            .watcher = &watcher,
            .appLauncher = &appLauncher,
        });

        QVERIFY(watcher.started_);

        // 1. Async catalog refresh populates apps and packages.
        controller.refreshCatalog();
        QTRY_VERIFY(!controller.isLoading());
        QCOMPARE(controller.totalAppCount(), 1);
        QCOMPARE(controller.totalPackageCount(), 4);
        QCOMPARE(controller.selectedApp().value(QStringLiteral("name")).toString(), QStringLiteral("Firefox"));

        // 1b. Launching selected application delegates to IAppLauncher and sets success banner.
        controller.openSelectedApp();
        QCOMPARE(appLauncher.launchedDesktopFiles().size(), 1);
        QCOMPARE(appLauncher.launchedDesktopFiles()[0], firefoxDesktop);
        QVERIFY(controller.successMessage().contains(QStringLiteral("Firefox")));

        // 2. Async update check annotates Firefox with available version.
        controller.checkUpdates();
        QTRY_VERIFY(!controller.isCheckingUpdates());
        QCOMPARE(controller.updateCount(), 1);
        QVERIFY(controller.selectedApp().value(QStringLiteral("hasUpdate")).toBool());

        // 2b. Single-package AUR update check + direct AUR update.
        controller.setActiveTab(oma::AppController::PackagesTab);
        controller.selectPackageByName(QStringLiteral("spotify"));
        controller.checkSelectedUpdate();
        QTRY_VERIFY(!controller.isCheckingSingleUpdate());
        QCOMPARE(controller.singleUpdateStatus(), QStringLiteral("update_available"));
        QCOMPARE(controller.singleUpdateTargetVersion(), QStringLiteral("1.2.52-1"));

        controller.updateSelectedAurPackage();
        QTRY_COMPARE(controller.operationStatus(), QStringLiteral("succeeded"));
        QVERIFY(controller.successMessage().contains(QStringLiteral("spotify")));
        controller.closeOperationDialog();

        // 3. Uninstall flow from Applications tab: analyze -> confirm -> stream output -> succeeded + success banner.
        controller.setActiveTab(oma::AppController::ApplicationsTab);
        priv.setNextOutput({.started = true, .exitCode = 0, .standardOutput = QStringLiteral("removing firefox...\n")});
        controller.requestUninstallSelected();
        QTRY_VERIFY(controller.removalDialogOpen());
        QVERIFY(!controller.pendingRemovalPlan().value(QStringLiteral("blocked")).toBool());
        QCOMPARE(controller.pendingRemovalPlan().value(QStringLiteral("displayName")).toString(), QStringLiteral("Firefox"));

        controller.confirmRemoval();
        QTRY_COMPARE(controller.operationStatus(), QStringLiteral("succeeded"));
        QCOMPARE(controller.operationDisplayName(), QStringLiteral("Firefox"));
        QVERIFY(controller.successMessage().contains(QStringLiteral("Firefox")));
        QVERIFY(controller.operationLog().contains(QStringLiteral("removing firefox")));
        controller.closeOperationDialog();
        QVERIFY(!controller.operationDialogOpen());

        // 4. Failed system update with conflict exposes terminal fallback.
        priv.setNextOutput({
            .started = true,
            .exitCode = 1,
            .standardError = QStringLiteral("error: failed to commit transaction (conflicting files)\nfoo exists in filesystem\n"),
        });
        controller.startSystemUpdate();
        QTRY_COMPARE(controller.operationStatus(), QStringLiteral("failed"));
        QVERIFY(controller.requiresTerminalFallback());
        controller.openTerminalFallback();
        QCOMPARE(term.launchedCommands().size(), 1);
        QVERIFY(term.launchedCommands()[0].contains(QStringLiteral("sudo pacman -Syu")));
        controller.closeOperationDialog();

        // 5. External watcher signal triggers catalog refresh.
        const int qiCallsBefore = proc.countCalls(QStringLiteral("pacman"), QStringLiteral("-Qi"));
        watcher.triggerPackagesChanged();
        QTRY_VERIFY(proc.countCalls(QStringLiteral("pacman"), QStringLiteral("-Qi")) > qiCallsBefore);
        QTRY_VERIFY(!controller.isLoading());
    }
};

QTEST_MAIN(ControllerTests)
#include "test_controller.moc"
