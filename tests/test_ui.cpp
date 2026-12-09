#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include "controllers/app_controller.h"
#include "omarchy/theme.h"
#include "omarchy/translator.h"

namespace {

// Find a visual item by objectName across Repeater, ListView, and Loader trees.
QQuickItem *findItem(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name) {
            return child;
        }
        if (auto *found = findItem(child, name)) {
            return found;
        }
    }
    return nullptr;
}

} // namespace

class UiTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle(QStringLiteral("Material")); }

    void controllerSwitchesTabsSafely() {
        oma::AppController controller;
        QCOMPARE(controller.activeTab(), static_cast<int>(oma::AppController::ApplicationsTab));

        QSignalSpy spy(&controller, &oma::AppController::activeTabChanged);
        controller.setActiveTab(oma::AppController::PackagesTab);
        QCOMPARE(controller.activeTab(), static_cast<int>(oma::AppController::PackagesTab));
        QCOMPARE(spy.count(), 1);

        // Setting the same tab or an out-of-range tab is a no-op.
        controller.setActiveTab(oma::AppController::PackagesTab);
        controller.setActiveTab(99);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(controller.activeTab(), static_cast<int>(oma::AppController::PackagesTab));
    }

    void windowDrivesTabsSearchSelectionDialogsWithZeroWarnings() {
        // Isolated temp language and theme so tests never depend on the host desktop.
        QTemporaryDir dir;
        Translator translator(dir.path() + QStringLiteral("/language"));
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        oma::AppController controller;

        controller.loadSnapshot(
            {
                {
                    .id = QStringLiteral("firefox"),
                    .name = QStringLiteral("Firefox"),
                    .comment = QStringLiteral("Fast web browser"),
                    .desktopFilePath = QStringLiteral("/usr/share/applications/firefox.desktop"),
                    .sourceKind = oma::domain::AppSourceKind::NativePackage,
                    .owningPackage = QStringLiteral("firefox"),
                    .version = QStringLiteral("134.0-1"),
                    .installedBytes = 250LL * 1024 * 1024,
                },
                {
                    .id = QStringLiteral("YouTube"),
                    .name = QStringLiteral("YouTube"),
                    .comment = QStringLiteral("Streaming web app"),
                    .desktopFilePath = QStringLiteral("/home/user/.local/share/applications/YouTube.desktop"),
                    .sourceKind = oma::domain::AppSourceKind::OmarchyWebApp,
                },
            },
            {
                {
                    .name = QStringLiteral("firefox"),
                    .version = QStringLiteral("134.0-1"),
                    .description = QStringLiteral("Mozilla Firefox"),
                    .repository = oma::domain::PackageRepoKind::Official,
                    .installReason = oma::domain::InstallReason::Explicit,
                    .installedBytes = 250LL * 1024 * 1024,
                },
                {
                    .name = QStringLiteral("spotify"),
                    .version = QStringLiteral("1.2.50-1"),
                    .description = QStringLiteral("Music streaming"),
                    .repository = oma::domain::PackageRepoKind::Aur,
                    .installReason = oma::domain::InstallReason::Explicit,
                    .installedBytes = 900LL * 1024 * 1024,
                },
            },
            {
                {
                    .packageName = QStringLiteral("firefox"),
                    .currentVersion = QStringLiteral("134.0-1"),
                    .targetVersion = QStringLiteral("134.0.1-1"),
                    .source = oma::domain::UpdateSource::Official,
                },
            });

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors) {
                warnings << error.toString();
            }
        });
        engine.rootContext()->setContextProperty(QStringLiteral("translator"), &translator);
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("controller"), &controller);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *tabStack = findItem(window->contentItem(), QStringLiteral("tabStack"));
        QVERIFY(tabStack);
        QCOMPARE(tabStack->property("currentIndex").toInt(), 0);

        // Detail pane shows the first selected app (Firefox).
        auto *appDetailTitle = findItem(window->contentItem(), QStringLiteral("appDetailTitle"));
        QVERIFY(appDetailTitle);
        QCOMPARE(appDetailTitle->property("text").toString(), QStringLiteral("Firefox"));

        // Down arrow moves selection to YouTube.
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(appDetailTitle->property("text").toString(), QStringLiteral("YouTube"));

        // `/` focuses search; typing '2' in search must NOT switch tabs.
        QTest::keyClick(window, '/');
        auto *appSearch = findItem(window->contentItem(), QStringLiteral("appSearchField"));
        QVERIFY(appSearch);
        QTRY_VERIFY(appSearch->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_2);
        QCOMPARE(controller.activeTab(), 0);
        QCOMPARE(appSearch->property("text").toString(), QStringLiteral("2"));

        // Escape clears search text, second Escape releases focus.
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(appSearch->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!appSearch->hasActiveFocus());

        // Now `2` switches to Packages tab and `1` switches back.
        QTest::keyClick(window, Qt::Key_2);
        QCOMPARE(controller.activeTab(), 1);
        QCOMPARE(tabStack->property("currentIndex").toInt(), 1);

        auto *pkgDetailTitle = findItem(window->contentItem(), QStringLiteral("pkgDetailTitle"));
        QVERIFY(pkgDetailTitle);
        QCOMPARE(pkgDetailTitle->property("text").toString(), QStringLiteral("firefox"));

        QTest::keyClick(window, Qt::Key_1);
        QCOMPARE(controller.activeTab(), 0);

        // ConfirmRemovalDialog opens and closes cleanly.
        controller.showRemovalPlanForTest({
            .targetName = QStringLiteral("firefox"),
            .targetKind = oma::domain::RemovalTargetKind::Package,
            .packagesToRemove = {QStringLiteral("firefox")},
            .reclaimedBytes = 250LL * 1024 * 1024,
        });
        auto *confirmDialog = window->findChild<QObject *>(QStringLiteral("confirmRemovalDialog"));
        QVERIFY(confirmDialog);
        QTRY_VERIFY(confirmDialog->property("opened").toBool());
        controller.cancelRemovalDialog();
        QTRY_VERIFY(!confirmDialog->property("visible").toBool());

        // OperationLogDialog opens with clear status card for both succeeded and failed states.
        controller.showOperationForTest(QStringLiteral("remove"), QStringLiteral("firefox"),
                                        QStringLiteral("succeeded"), QStringLiteral("removing firefox...\n"),
                                        QString(), false, QStringLiteral("Firefox"), 1, QStringLiteral("250.0 MiB"));
        auto *opDialog = window->findChild<QObject *>(QStringLiteral("operationLogDialog"));
        QVERIFY(opDialog);
        QTRY_VERIFY(opDialog->property("opened").toBool());
        controller.closeOperationDialog();
        QTRY_VERIFY(!opDialog->property("visible").toBool());

        controller.showOperationForTest(QStringLiteral("update"), QString(), QStringLiteral("failed"),
                                        QStringLiteral("conflicting files\n"), QStringLiteral("Update failed"), true);
        QTRY_VERIFY(opDialog->property("opened").toBool());
        controller.closeOperationDialog();
        QTRY_VERIFY(!opDialog->property("visible").toBool());

        // `?` opens the shortcut overlay and Escape closes it.
        auto *help = window->findChild<QObject *>(QStringLiteral("help"));
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join(QLatin1Char('\n'))));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(UiTests)
#include "test_ui.moc"
