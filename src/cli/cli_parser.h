#pragma once

#include <QString>
#include <QStringList>

namespace oma::cli {

enum class CliCommand {
    LaunchGui,
    Help,
    Version,
    ListApps,
    ListPackages,
    Updates,
    Check,
    Inspect,
    Invalid,
};

enum class PackageListFilter {
    Explicit,
    All,
    Aur,
    Orphans,
};

struct CliOptions {
    CliCommand command = CliCommand::LaunchGui;
    bool json = false;
    PackageListFilter packageFilter = PackageListFilter::Explicit;
    QString inspectTarget = {};
    QString errorMessage = {};
};

// Pure command-line argument parser. Designed to run before QGuiApplication
// so headless commands never require a display server.
class CliParser {
public:
    static CliOptions parse(const QStringList &arguments);
    static CliOptions parseArgv(int argc, char *argv[]);
    static QString helpText();
};

} // namespace oma::cli
