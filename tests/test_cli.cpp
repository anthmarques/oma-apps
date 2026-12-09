#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QtTest>

#include "cli/cli_parser.h"
#include "cli/cli_runner.h"
#include "fakes/fake_process_runner.h"

namespace {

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

class CliTests : public QObject {
    Q_OBJECT

private slots:
    void parsesValidCommandsAndFlags() {
        QCOMPARE(oma::cli::CliParser::parse({}).command, oma::cli::CliCommand::LaunchGui);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("open")}).command, oma::cli::CliCommand::LaunchGui);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("--help")}).command, oma::cli::CliCommand::Help);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("-v")}).command, oma::cli::CliCommand::Version);

        const auto apps = oma::cli::CliParser::parse({QStringLiteral("list"), QStringLiteral("apps"),
                                                      QStringLiteral("--json")});
        QCOMPARE(apps.command, oma::cli::CliCommand::ListApps);
        QVERIFY(apps.json);

        const auto pkgsDefault = oma::cli::CliParser::parse({QStringLiteral("list"), QStringLiteral("packages")});
        QCOMPARE(pkgsDefault.command, oma::cli::CliCommand::ListPackages);
        QCOMPARE(pkgsDefault.packageFilter, oma::cli::PackageListFilter::Explicit);
        QVERIFY(!pkgsDefault.json);

        const auto pkgsAur = oma::cli::CliParser::parse(
            {QStringLiteral("list"), QStringLiteral("packages"), QStringLiteral("--aur"), QStringLiteral("--json")});
        QCOMPARE(pkgsAur.command, oma::cli::CliCommand::ListPackages);
        QCOMPARE(pkgsAur.packageFilter, oma::cli::PackageListFilter::Aur);
        QVERIFY(pkgsAur.json);

        const auto updates = oma::cli::CliParser::parse({QStringLiteral("updates"), QStringLiteral("--json")});
        QCOMPARE(updates.command, oma::cli::CliCommand::Updates);
        QVERIFY(updates.json);

        const auto check = oma::cli::CliParser::parse(
            {QStringLiteral("check"), QStringLiteral("spotify"), QStringLiteral("--json")});
        QCOMPARE(check.command, oma::cli::CliCommand::Check);
        QCOMPARE(check.inspectTarget, QStringLiteral("spotify"));
        QVERIFY(check.json);

        const auto inspect = oma::cli::CliParser::parse(
            {QStringLiteral("inspect"), QStringLiteral("firefox"), QStringLiteral("--json")});
        QCOMPARE(inspect.command, oma::cli::CliCommand::Inspect);
        QCOMPARE(inspect.inspectTarget, QStringLiteral("firefox"));
        QVERIFY(inspect.json);
    }

    void rejectsInvalidArgumentsWithClearErrors() {
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("unknown")}).command, oma::cli::CliCommand::Invalid);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("list")}).command, oma::cli::CliCommand::Invalid);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("list"), QStringLiteral("widgets")}).command,
                 oma::cli::CliCommand::Invalid);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("list"), QStringLiteral("packages"),
                                             QStringLiteral("--aur"), QStringLiteral("--orphans")})
                     .command,
                 oma::cli::CliCommand::Invalid);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("inspect")}).command, oma::cli::CliCommand::Invalid);
        QCOMPARE(oma::cli::CliParser::parse({QStringLiteral("updates"), QStringLiteral("--bogus")}).command,
                 oma::cli::CliCommand::Invalid);
    }

    void executesListUpdatesAndInspectJsonContracts() {
        QTemporaryDir root;
        const QString appsDir = root.filePath(QStringLiteral("apps"));
        const QString firefoxDesktop = appsDir + QStringLiteral("/firefox.desktop");
        const QString webAppDesktop = appsDir + QStringLiteral("/YouTube.desktop");
        QVERIFY(writeText(firefoxDesktop,
                          QStringLiteral("[Desktop Entry]\nType=Application\nName=Firefox\nExec=firefox %u\n")));
        QVERIFY(writeText(
            webAppDesktop,
            QStringLiteral("[Desktop Entry]\nType=Application\nName=YouTube\nExec=omarchy-launch-webapp https://youtube.com\n")));

        oma::testing::FakeProcessRunner processRunner;
        processRunner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qi")},
                                  {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/pacman_qi_sample.txt"))});
        processRunner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qqm")},
                                  {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("spotify\n")});
        processRunner.addResponse(QStringLiteral("pacman"), {QStringLiteral("-Qdtq")},
                                  {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("liborphan\n")});
        processRunner.addMatcherResponse(
            [](const oma::infra::ProcessRequest &req) {
                return req.program == QStringLiteral("pacman") && !req.arguments.isEmpty()
                    && req.arguments[0] == QStringLiteral("-Qo");
            },
            {.started = true, .exitCode = 0, .standardOutput = firefoxDesktop + QStringLiteral(" is owned by firefox 134.0-1\n")});
        processRunner.addResponse(
            QStringLiteral("pacman"),
            {QStringLiteral("-Rsp"), QStringLiteral("--print-format"), QStringLiteral("%n %s"), QStringLiteral("firefox")},
            {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("firefox 257425408\n")});
        processRunner.addResponse(QStringLiteral("checkupdates"), {QStringLiteral("--nocolor")},
                                  {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/checkupdates_sample.txt"))});
        processRunner.addResponse(QStringLiteral("yay"), {QStringLiteral("-Qua"), QStringLiteral("--color"), QStringLiteral("never")},
                                  {.started = true, .exitCode = 0, .standardOutput = readFixture(QStringLiteral("fixtures/yay_qua_sample.txt"))});
        processRunner.addResponse(
            QStringLiteral("yay"),
            {QStringLiteral("-Si"), QStringLiteral("--aur"), QStringLiteral("--color"), QStringLiteral("never"),
             QStringLiteral("spotify")},
            {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("Name : spotify\nVersion : 1.2.52-1\n")});
        processRunner.setCommandExists(QStringLiteral("vercmp"), true);
        processRunner.addResponse(QStringLiteral("vercmp"), {QStringLiteral("1.2.50-1"), QStringLiteral("1.2.52-1")},
                                  {.started = true, .exitCode = 0, .standardOutput = QStringLiteral("-1\n")});

        oma::services::PackageCatalogService catalog(processRunner);
        oma::services::ApplicationDiscoveryService discovery(catalog, {appsDir});
        oma::services::UpdateCheckService updateCheck(processRunner);
        oma::services::RemovalAnalyzerService removalAnalyzer(processRunner);
        oma::cli::CliRunner cli(catalog, discovery, updateCheck, removalAnalyzer);

        // 1. list apps --json
        {
            const auto out = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("list"), QStringLiteral("apps"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(out.exitCode, 0);
            const QJsonObject doc = QJsonDocument::fromJson(out.stdoutText.toUtf8()).object();
            QCOMPARE(doc.value(QStringLiteral("count")).toInt(), 2);
            const QJsonArray arr = doc.value(QStringLiteral("applications")).toArray();
            QCOMPARE(arr[0].toObject().value(QStringLiteral("name")).toString(), QStringLiteral("Firefox"));
            QCOMPARE(arr[0].toObject().value(QStringLiteral("source")).toString(), QStringLiteral("native_package"));
            QCOMPARE(arr[1].toObject().value(QStringLiteral("source")).toString(), QStringLiteral("omarchy_webapp"));
        }

        // 2. list packages --aur --json and --orphans --json
        {
            const auto aurOut = cli.execute(
                oma::cli::CliParser::parse(
                    {QStringLiteral("list"), QStringLiteral("packages"), QStringLiteral("--aur"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(aurOut.exitCode, 0);
            const QJsonObject doc = QJsonDocument::fromJson(aurOut.stdoutText.toUtf8()).object();
            QCOMPARE(doc.value(QStringLiteral("count")).toInt(), 1);
            QCOMPARE(doc.value(QStringLiteral("filter")).toString(), QStringLiteral("aur"));
            QCOMPARE(doc.value(QStringLiteral("packages")).toArray()[0].toObject().value(QStringLiteral("name")).toString(),
                     QStringLiteral("spotify"));

            const auto orphanOut = cli.execute(
                oma::cli::CliParser::parse(
                    {QStringLiteral("list"), QStringLiteral("packages"), QStringLiteral("--orphans"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(orphanOut.exitCode, 0);
            const QJsonObject orphanDoc = QJsonDocument::fromJson(orphanOut.stdoutText.toUtf8()).object();
            QCOMPARE(orphanDoc.value(QStringLiteral("count")).toInt(), 1);
            QCOMPARE(orphanDoc.value(QStringLiteral("packages")).toArray()[0].toObject().value(QStringLiteral("name")).toString(),
                     QStringLiteral("liborphan"));
        }

        // 3. updates --json
        {
            const auto out = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("updates"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(out.exitCode, 0);
            const QJsonObject doc = QJsonDocument::fromJson(out.stdoutText.toUtf8()).object();
            QCOMPARE(doc.value(QStringLiteral("count")).toInt(), 4);
            QVERIFY(doc.value(QStringLiteral("official_checked")).toBool());
            QVERIFY(doc.value(QStringLiteral("aur_checked")).toBool());
        }

        // 4. inspect native app, web app, and unknown target
        {
            const auto appOut = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("inspect"), QStringLiteral("Firefox"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(appOut.exitCode, 0);
            const QJsonObject doc = QJsonDocument::fromJson(appOut.stdoutText.toUtf8()).object();
            QCOMPARE(doc.value(QStringLiteral("kind")).toString(), QStringLiteral("application"));
            QVERIFY(!doc.value(QStringLiteral("removal_plan")).toObject().value(QStringLiteral("blocked")).toBool());

            const auto webOut = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("inspect"), QStringLiteral("YouTube"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(webOut.exitCode, 0);
            const QJsonObject webDoc = QJsonDocument::fromJson(webOut.stdoutText.toUtf8()).object();
            QCOMPARE(webDoc.value(QStringLiteral("removal_plan")).toObject().value(QStringLiteral("target_kind")).toString(),
                     QStringLiteral("webapp"));

            const auto missingOut = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("inspect"), QStringLiteral("does-not-exist")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(missingOut.exitCode, 1);
            QVERIFY(missingOut.stderrText.contains(QStringLiteral("does-not-exist")));
        }

        // 5. check <name> --json (AUR package, web app, and unknown)
        {
            const auto checkAur = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("check"), QStringLiteral("spotify"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(checkAur.exitCode, 0);
            const QJsonObject doc = QJsonDocument::fromJson(checkAur.stdoutText.toUtf8()).object();
            QCOMPARE(doc.value(QStringLiteral("status")).toString(), QStringLiteral("update_available"));
            QCOMPARE(doc.value(QStringLiteral("target_version")).toString(), QStringLiteral("1.2.52-1"));

            const auto checkWeb = cli.execute(
                oma::cli::CliParser::parse({QStringLiteral("check"), QStringLiteral("YouTube"), QStringLiteral("--json")}),
                QStringLiteral("0.1.0"));
            QCOMPARE(checkWeb.exitCode, 0);
            const QJsonObject webDoc = QJsonDocument::fromJson(checkWeb.stdoutText.toUtf8()).object();
            QCOMPARE(webDoc.value(QStringLiteral("status")).toString(), QStringLiteral("not_managed"));
        }
    }

    void binaryRunsHeadlesslyWithoutDisplay() {
        QProcessEnvironment headlessEnv = QProcessEnvironment::systemEnvironment();
        headlessEnv.remove(QStringLiteral("DISPLAY"));
        headlessEnv.remove(QStringLiteral("WAYLAND_DISPLAY"));
        headlessEnv.remove(QStringLiteral("QT_QPA_PLATFORM"));

        auto runBinary = [&](const QStringList &args) {
            QProcess proc;
            proc.setProcessEnvironment(headlessEnv);
            proc.start(QStringLiteral(OMA_APPS_BINARY), args);
            proc.waitForFinished(10000);
            return proc.exitCode() == 0
                ? QPair<int, QString>{0, QString::fromUtf8(proc.readAllStandardOutput())}
                : QPair<int, QString>{proc.exitCode(), QString::fromUtf8(proc.readAllStandardError())};
        };

        const auto [helpCode, helpOut] = runBinary({QStringLiteral("--help")});
        QCOMPARE(helpCode, 0);
        QVERIFY(helpOut.contains(QStringLiteral("oma-apps")));
        QVERIFY(helpOut.contains(QStringLiteral("list apps")));

        const auto [verCode, verOut] = runBinary({QStringLiteral("--version")});
        QCOMPARE(verCode, 0);
        QVERIFY(verOut.startsWith(QStringLiteral("oma-apps ")));

        const auto [badCode, badErr] = runBinary({QStringLiteral("not-a-command")});
        QCOMPARE(badCode, 2);
        QVERIFY(badErr.contains(QStringLiteral("Unknown command")));
    }
};

QTEST_MAIN(CliTests)
#include "test_cli.moc"
