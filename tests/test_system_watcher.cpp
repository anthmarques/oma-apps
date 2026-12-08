#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "infra/package_system_watcher.h"

namespace {

bool touchFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("x") == 1;
}

} // namespace

class SystemWatcherTests : public QObject {
    Q_OBJECT

private slots:
    void emitsDebouncedSignalsIndependently() {
        QTemporaryDir root;
        const QString pacmanDir = root.filePath(QStringLiteral("pacman_local"));
        const QString appsDir = root.filePath(QStringLiteral("apps"));
        QVERIFY(QDir().mkpath(pacmanDir));
        QVERIFY(QDir().mkpath(appsDir));

        oma::infra::PackageSystemWatcher watcher(pacmanDir, {appsDir}, 40);
        QSignalSpy pkgSpy(&watcher, &oma::infra::IFilesystemWatcher::packagesChanged);
        QSignalSpy appSpy(&watcher, &oma::infra::IFilesystemWatcher::applicationsChanged);
        watcher.start();

        // A burst of writes in pacmanDir collapses into a single packagesChanged signal.
        QVERIFY(touchFile(pacmanDir + QStringLiteral("/pkg1")));
        QVERIFY(touchFile(pacmanDir + QStringLiteral("/pkg2")));
        QVERIFY(touchFile(pacmanDir + QStringLiteral("/pkg3")));

        QTRY_COMPARE(pkgSpy.count(), 1);
        QTest::qWait(80);
        QCOMPARE(pkgSpy.count(), 1);
        QCOMPARE(appSpy.count(), 0);

        // Writing to appsDir fires applicationsChanged only.
        QVERIFY(touchFile(appsDir + QStringLiteral("/demo.desktop")));
        QTRY_COMPARE(appSpy.count(), 1);
        QCOMPARE(pkgSpy.count(), 1);

        // After stop(), further changes do not emit signals.
        watcher.stop();
        QVERIFY(touchFile(appsDir + QStringLiteral("/demo2.desktop")));
        QTest::qWait(80);
        QCOMPARE(appSpy.count(), 1);
    }

    void armsWatchWhenMissingApplicationDirIsCreatedLater() {
        QTemporaryDir root;
        const QString pacmanDir = root.filePath(QStringLiteral("pacman_local"));
        const QString futureAppsDir = root.filePath(QStringLiteral("share/applications"));
        QVERIFY(QDir().mkpath(pacmanDir));

        oma::infra::PackageSystemWatcher watcher(pacmanDir, {futureAppsDir}, 30);
        QSignalSpy appSpy(&watcher, &oma::infra::IFilesystemWatcher::applicationsChanged);
        watcher.start();

        // Creating the missing hierarchy triggers re-arming.
        QVERIFY(QDir().mkpath(futureAppsDir));
        QTRY_VERIFY(appSpy.count() >= 1);
        const int beforeWrite = appSpy.count();

        // Subsequent writes directly inside the newly created directory are observed.
        QVERIFY(touchFile(futureAppsDir + QStringLiteral("/webapp.desktop")));
        QTRY_VERIFY(appSpy.count() > beforeWrite);
    }
};

QTEST_MAIN(SystemWatcherTests)
#include "test_system_watcher.moc"
