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
        if (child->objectName() == name)
            return child;
        if (auto *found = findItem(child, name))
            return found;
    }
    return nullptr;
}

} // namespace

class UiTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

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

    void windowLoadsAndAnswersTheKeyboard() {
        // Isolated temp language and theme so tests never depend on the host desktop.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        oma::AppController controller;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("controller", &controller);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());

        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *tabStack = findItem(window->contentItem(), "tabStack");
        QVERIFY(tabStack);
        QCOMPARE(tabStack->property("currentIndex").toInt(), 0);

        // The active tab button caption reads cleanly on the fallback accent.
        auto *appsButton = findItem(window->contentItem(), "applicationsTabButton");
        QVERIFY(appsButton);
        QCOMPARE(appsButton->property("contentItem").value<QQuickItem *>()->property("color").value<QColor>(),
                 theme.accentForeground());

        // Keyboard shortcuts switch between Applications (1) and Packages (2).
        QTest::keyClick(window, Qt::Key_2);
        QCOMPARE(controller.activeTab(), 1);
        QCOMPARE(tabStack->property("currentIndex").toInt(), 1);

        QTest::keyClick(window, Qt::Key_1);
        QCOMPARE(controller.activeTab(), 0);
        QCOMPARE(tabStack->property("currentIndex").toInt(), 0);

        // `?` opens the shortcut overlay and Escape closes it.
        auto *help = window->findChild<QObject *>("help");
        QVERIFY(help);
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(UiTests)
#include "test_ui.moc"
