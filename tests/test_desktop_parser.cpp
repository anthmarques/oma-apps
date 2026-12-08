#include <QtTest>

#include "services/desktop_entry_parser.h"

class DesktopParserTests : public QObject {
    Q_OBJECT

private slots:
    void parsesNativeDesktopEntryAndIgnoresActionSections() {
        const QString path = QFINDTESTDATA("fixtures/firefox.desktop");
        const auto parsed = oma::services::DesktopEntryParser::parseFile(path, QStringLiteral("firefox"));
        QVERIFY(parsed.has_value());
        QVERIFY(parsed->isUserVisible());
        QCOMPARE(parsed->id, QStringLiteral("firefox"));
        QCOMPARE(parsed->name, QStringLiteral("Firefox"));
        QCOMPARE(parsed->genericName, QStringLiteral("Web Browser"));
        QCOMPARE(parsed->comment, QStringLiteral("Browse the World Wide Web"));
        QCOMPARE(parsed->iconName, QStringLiteral("firefox"));
        QCOMPARE(parsed->execCommand, QStringLiteral("/usr/lib/firefox/firefox %u"));
        QCOMPARE(parsed->categories, (QStringList{QStringLiteral("Network"), QStringLiteral("WebBrowser")}));
        QVERIFY(!parsed->isOmarchyWebApp);
    }

    void picksLocalizedKeysWithFallback() {
        const QString path = QFINDTESTDATA("fixtures/firefox.desktop");

        const auto ptBr = oma::services::DesktopEntryParser::parseFile(path, QStringLiteral("firefox"),
                                                                       QStringLiteral("pt-BR"));
        QVERIFY(ptBr.has_value());
        QCOMPARE(ptBr->name, QStringLiteral("Firefox"));
        QCOMPARE(ptBr->comment, QStringLiteral("Navegue pela Web com privacidade"));

        const auto ptPt = oma::services::DesktopEntryParser::parseFile(path, QStringLiteral("firefox"),
                                                                       QStringLiteral("pt-PT"));
        QVERIFY(ptPt.has_value());
        QCOMPARE(ptPt->comment, QStringLiteral("Navegue na Web"));

        const auto da = oma::services::DesktopEntryParser::parseFile(path, QStringLiteral("firefox"),
                                                                     QStringLiteral("da"));
        QVERIFY(da.has_value());
        QCOMPARE(da->name, QStringLiteral("Firefox Browser"));
    }

    void detectsOmarchyWebApps() {
        const QString path = QFINDTESTDATA("fixtures/youtube_webapp.desktop");
        const auto parsed = oma::services::DesktopEntryParser::parseFile(path, QStringLiteral("YouTube"));
        QVERIFY(parsed.has_value());
        QVERIFY(parsed->isUserVisible());
        QVERIFY(parsed->isOmarchyWebApp);
        QCOMPARE(parsed->name, QStringLiteral("YouTube"));

        QVERIFY(oma::services::DesktopEntryParser::isOmarchyWebAppExec(
            QStringLiteral("omarchy-webapp-handler-hey %u")));
        QVERIFY(!oma::services::DesktopEntryParser::isOmarchyWebAppExec(QStringLiteral("/usr/bin/firefox %u")));
    }

    void respectsNoDisplayHiddenAndType() {
        const auto noDisplay = oma::services::DesktopEntryParser::parseContent(
            QStringLiteral("[Desktop Entry]\nType=Application\nName=Helper\nExec=/bin/true\nNoDisplay=true\n"),
            QStringLiteral("/usr/share/applications/helper.desktop"));
        QVERIFY(noDisplay.has_value());
        QVERIFY(noDisplay->noDisplay);
        QVERIFY(!noDisplay->isUserVisible());

        const auto hidden = oma::services::DesktopEntryParser::parseContent(
            QStringLiteral("[Desktop Entry]\nType=Application\nName=Old\nExec=/bin/true\nHidden=true\n"),
            QStringLiteral("/home/user/.local/share/applications/old.desktop"));
        QVERIFY(hidden.has_value());
        QVERIFY(hidden->hidden);
        QVERIFY(!hidden->isUserVisible());

        const auto linkType = oma::services::DesktopEntryParser::parseContent(
            QStringLiteral("[Desktop Entry]\nType=Link\nName=Docs\nURL=https://example.com\n"),
            QStringLiteral("/usr/share/applications/docs.desktop"));
        QVERIFY(linkType.has_value());
        QVERIFY(!linkType->isUserVisible());
    }

    void rejectsMissingDesktopEntrySection() {
        const auto invalid = oma::services::DesktopEntryParser::parseContent(
            QStringLiteral("# Not a desktop entry\nName=Foo\n"), QStringLiteral("/tmp/bad.desktop"));
        QVERIFY(!invalid.has_value());
    }
};

QTEST_MAIN(DesktopParserTests)
#include "test_desktop_parser.moc"
