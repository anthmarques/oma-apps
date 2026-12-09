#include "cli/cli_parser.h"

namespace oma::cli {

namespace {

CliOptions makeError(const QString &message) {
    return {
        .command = CliCommand::Invalid,
        .errorMessage = message,
    };
}

} // namespace

CliOptions CliParser::parseArgv(int argc, char *argv[]) {
    QStringList args;
    args.reserve(argc > 1 ? argc - 1 : 0);
    for (int i = 1; i < argc; ++i) {
        args.push_back(QString::fromLocal8Bit(argv[i]));
    }
    return parse(args);
}

CliOptions CliParser::parse(const QStringList &arguments) {
    if (arguments.isEmpty()) {
        return {.command = CliCommand::LaunchGui};
    }

    const QString &first = arguments[0];

    if (first == QStringLiteral("-h") || first == QStringLiteral("--help") || first == QStringLiteral("help")) {
        return {.command = CliCommand::Help};
    }
    if (first == QStringLiteral("-v") || first == QStringLiteral("--version")) {
        return {.command = CliCommand::Version};
    }
    if (first == QStringLiteral("open")) {
        if (arguments.size() > 1) {
            return makeError(QStringLiteral("'open' does not accept extra arguments: %1").arg(arguments[1]));
        }
        return {.command = CliCommand::LaunchGui};
    }

    if (first == QStringLiteral("list")) {
        if (arguments.size() < 2) {
            return makeError(QStringLiteral("Missing subcommand for 'list' (expected 'apps' or 'packages')"));
        }
        const QString &target = arguments[1];
        if (target == QStringLiteral("apps")) {
            CliOptions opts{.command = CliCommand::ListApps};
            for (qsizetype i = 2; i < arguments.size(); ++i) {
                if (arguments[i] == QStringLiteral("--json")) {
                    opts.json = true;
                } else {
                    return makeError(QStringLiteral("Unknown flag for 'list apps': %1").arg(arguments[i]));
                }
            }
            return opts;
        }
        if (target == QStringLiteral("packages")) {
            CliOptions opts{.command = CliCommand::ListPackages};
            bool filterSet = false;
            auto setFilter = [&](PackageListFilter filter) -> bool {
                if (filterSet && opts.packageFilter != filter) {
                    return false;
                }
                opts.packageFilter = filter;
                filterSet = true;
                return true;
            };
            for (qsizetype i = 2; i < arguments.size(); ++i) {
                const QString &arg = arguments[i];
                if (arg == QStringLiteral("--json")) {
                    opts.json = true;
                } else if (arg == QStringLiteral("--explicit")) {
                    if (!setFilter(PackageListFilter::Explicit)) {
                        return makeError(QStringLiteral("Conflicting package filter flags"));
                    }
                } else if (arg == QStringLiteral("--all")) {
                    if (!setFilter(PackageListFilter::All)) {
                        return makeError(QStringLiteral("Conflicting package filter flags"));
                    }
                } else if (arg == QStringLiteral("--aur")) {
                    if (!setFilter(PackageListFilter::Aur)) {
                        return makeError(QStringLiteral("Conflicting package filter flags"));
                    }
                } else if (arg == QStringLiteral("--orphans")) {
                    if (!setFilter(PackageListFilter::Orphans)) {
                        return makeError(QStringLiteral("Conflicting package filter flags"));
                    }
                } else {
                    return makeError(QStringLiteral("Unknown flag for 'list packages': %1").arg(arg));
                }
            }
            return opts;
        }
        return makeError(QStringLiteral("Unknown 'list' target: %1 (expected 'apps' or 'packages')").arg(target));
    }

    if (first == QStringLiteral("updates")) {
        CliOptions opts{.command = CliCommand::Updates};
        for (qsizetype i = 1; i < arguments.size(); ++i) {
            if (arguments[i] == QStringLiteral("--json")) {
                opts.json = true;
            } else {
                return makeError(QStringLiteral("Unknown flag for 'updates': %1").arg(arguments[i]));
            }
        }
        return opts;
    }

    if (first == QStringLiteral("check")) {
        CliOptions opts{.command = CliCommand::Check};
        for (qsizetype i = 1; i < arguments.size(); ++i) {
            const QString &arg = arguments[i];
            if (arg == QStringLiteral("--json")) {
                opts.json = true;
            } else if (arg.startsWith(QLatin1Char('-'))) {
                return makeError(QStringLiteral("Unknown flag for 'check': %1").arg(arg));
            } else if (opts.inspectTarget.isEmpty()) {
                opts.inspectTarget = arg;
            } else {
                return makeError(QStringLiteral("Unexpected extra argument for 'check': %1").arg(arg));
            }
        }
        if (opts.inspectTarget.isEmpty()) {
            return makeError(QStringLiteral("Missing application or package name for 'check'"));
        }
        return opts;
    }

    if (first == QStringLiteral("inspect")) {
        CliOptions opts{.command = CliCommand::Inspect};
        for (qsizetype i = 1; i < arguments.size(); ++i) {
            const QString &arg = arguments[i];
            if (arg == QStringLiteral("--json")) {
                opts.json = true;
            } else if (arg.startsWith(QLatin1Char('-'))) {
                return makeError(QStringLiteral("Unknown flag for 'inspect': %1").arg(arg));
            } else if (opts.inspectTarget.isEmpty()) {
                opts.inspectTarget = arg;
            } else {
                return makeError(QStringLiteral("Unexpected extra argument for 'inspect': %1").arg(arg));
            }
        }
        if (opts.inspectTarget.isEmpty()) {
            return makeError(QStringLiteral("Missing application or package name for 'inspect'"));
        }
        return opts;
    }

    return makeError(QStringLiteral("Unknown command: %1 (run 'oma-apps --help' for usage)").arg(first));
}

QString CliParser::helpText() {
    return QStringLiteral(
        "oma-apps - Manage installed applications and system packages on Omarchy\n"
        "\n"
        "Usage:\n"
        "  oma-apps [open]                                        Launch the desktop window\n"
        "  oma-apps list apps [--json]                            List installed desktop & web apps\n"
        "  oma-apps list packages [--explicit|--all|--aur|--orphans] [--json]\n"
        "                                                         List installed packages\n"
        "  oma-apps updates [--json]                              Check pending official & AUR updates\n"
        "  oma-apps check <name> [--json]                         Check update status for a single app or package\n"
        "  oma-apps inspect <name> [--json]                       Inspect app/package metadata & removal plan\n"
        "  oma-apps --help | -h                                   Show this help message\n"
        "  oma-apps --version | -v                                Show version\n");
}

} // namespace oma::cli
