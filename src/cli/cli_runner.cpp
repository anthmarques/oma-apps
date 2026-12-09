#include "cli/cli_runner.h"

#include "cli/json_serializer.h"

#include <QJsonArray>
#include <QJsonObject>

namespace oma::cli {

namespace {

QString formatBytes(qint64 bytes) {
    if (bytes <= 0) {
        return QStringLiteral("0 B");
    }
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = kKiB * 1024.0;
    constexpr double kGiB = kMiB * 1024.0;
    if (bytes >= static_cast<qint64>(kGiB)) {
        return QString::number(static_cast<double>(bytes) / kGiB, 'f', 2) + QStringLiteral(" GiB");
    }
    if (bytes >= static_cast<qint64>(kMiB)) {
        return QString::number(static_cast<double>(bytes) / kMiB, 'f', 2) + QStringLiteral(" MiB");
    }
    if (bytes >= static_cast<qint64>(kKiB)) {
        return QString::number(static_cast<double>(bytes) / kKiB, 'f', 1) + QStringLiteral(" KiB");
    }
    return QString::number(bytes) + QStringLiteral(" B");
}

bool matchesFilter(const domain::InstalledPackage &pkg, PackageListFilter filter) {
    switch (filter) {
    case PackageListFilter::Explicit:
        return pkg.installReason == domain::InstallReason::Explicit;
    case PackageListFilter::All:
        return true;
    case PackageListFilter::Aur:
        return pkg.repository == domain::PackageRepoKind::Aur;
    case PackageListFilter::Orphans:
        return pkg.isOrphan;
    }
    return true;
}

} // namespace

CliRunner::CliRunner(services::PackageCatalogService &packageCatalog,
                     services::ApplicationDiscoveryService &appDiscovery,
                     services::UpdateCheckService &updateCheck,
                     services::RemovalAnalyzerService &removalAnalyzer)
    : packageCatalog_(packageCatalog),
      appDiscovery_(appDiscovery),
      updateCheck_(updateCheck),
      removalAnalyzer_(removalAnalyzer) {}

CliOutput CliRunner::execute(const CliOptions &options, const QString &version) const {
    switch (options.command) {
    case CliCommand::Help:
        return {.exitCode = 0, .stdoutText = CliParser::helpText()};
    case CliCommand::Version:
        return {.exitCode = 0, .stdoutText = QStringLiteral("oma-apps %1\n").arg(version)};
    case CliCommand::Invalid:
        return {.exitCode = 2, .stderrText = options.errorMessage + QLatin1Char('\n')};
    case CliCommand::ListApps:
        return runListApps(options.json);
    case CliCommand::ListPackages:
        return runListPackages(options.packageFilter, options.json);
    case CliCommand::Updates:
        return runUpdates(options.json);
    case CliCommand::Check:
        return runCheck(options.inspectTarget, options.json);
    case CliCommand::Inspect:
        return runInspect(options.inspectTarget, options.json);
    case CliCommand::LaunchGui:
        return {.exitCode = 0};
    }
    return {.exitCode = 2, .stderrText = QStringLiteral("Unhandled CLI command\n")};
}

CliOutput CliRunner::runListApps(bool json) const {
    const auto pkgResult = packageCatalog_.loadInstalledPackages();
    if (!pkgResult.ok()) {
        return {.exitCode = 1, .stderrText = pkgResult.error + QLatin1Char('\n')};
    }

    const auto apps = appDiscovery_.discoverApplications(pkgResult.packages);

    if (json) {
        QJsonObject root;
        root.insert(QStringLiteral("count"), static_cast<int>(apps.size()));
        root.insert(QStringLiteral("applications"), JsonSerializer::toJsonArray(apps));
        return {.exitCode = 0, .stdoutText = JsonSerializer::formatDocument(root)};
    }

    QString out;
    for (const auto &app : apps) {
        out += QStringLiteral("%1\t%2\t%3\t%4\n")
                   .arg(app.name, JsonSerializer::toString(app.sourceKind),
                        app.owningPackage.isEmpty() ? QStringLiteral("-") : app.owningPackage,
                        app.installedBytes > 0 ? formatBytes(app.installedBytes) : QStringLiteral("-"));
    }
    return {.exitCode = 0, .stdoutText = out};
}

CliOutput CliRunner::runListPackages(PackageListFilter filter, bool json) const {
    const auto pkgResult = packageCatalog_.loadInstalledPackages();
    if (!pkgResult.ok()) {
        return {.exitCode = 1, .stderrText = pkgResult.error + QLatin1Char('\n')};
    }

    QVector<domain::InstalledPackage> filtered;
    for (const auto &pkg : pkgResult.packages) {
        if (matchesFilter(pkg, filter)) {
            filtered.push_back(pkg);
        }
    }

    if (json) {
        QJsonObject root;
        root.insert(QStringLiteral("count"), static_cast<int>(filtered.size()));
        root.insert(QStringLiteral("filter"), JsonSerializer::toString(filter));
        root.insert(QStringLiteral("packages"), JsonSerializer::toJsonArray(filtered));
        return {.exitCode = 0, .stdoutText = JsonSerializer::formatDocument(root)};
    }

    QString out;
    for (const auto &pkg : filtered) {
        out += QStringLiteral("%1\t%2\t%3\t%4\n")
                   .arg(pkg.name, pkg.version, JsonSerializer::toString(pkg.repository),
                        formatBytes(pkg.installedBytes));
    }
    return {.exitCode = 0, .stdoutText = out};
}

CliOutput CliRunner::runUpdates(bool json) const {
    const auto updateResult = updateCheck_.checkUpdates();
    if (!updateResult.ok()) {
        return {.exitCode = 1, .stderrText = updateResult.error + QLatin1Char('\n')};
    }

    if (json) {
        QJsonArray warningsArr;
        for (const QString &w : updateResult.warnings) {
            warningsArr.append(w);
        }
        QJsonObject root;
        root.insert(QStringLiteral("count"), static_cast<int>(updateResult.updates.size()));
        root.insert(QStringLiteral("official_checked"), updateResult.officialChecked);
        root.insert(QStringLiteral("aur_checked"), updateResult.aurChecked);
        root.insert(QStringLiteral("warnings"), warningsArr);
        root.insert(QStringLiteral("updates"), JsonSerializer::toJsonArray(updateResult.updates));
        return {.exitCode = 0, .stdoutText = JsonSerializer::formatDocument(root)};
    }

    QString out;
    if (updateResult.updates.isEmpty()) {
        out = QStringLiteral("All packages are up to date.\n");
    } else {
        for (const auto &u : updateResult.updates) {
            out += QStringLiteral("%1\t%2 -> %3\t[%4]\n")
                       .arg(u.packageName, u.currentVersion, u.targetVersion, JsonSerializer::toString(u.source));
        }
    }

    QString err;
    for (const QString &w : updateResult.warnings) {
        err += QStringLiteral("warning: %1\n").arg(w);
    }
    return {.exitCode = 0, .stdoutText = out, .stderrText = err};
}

CliOutput CliRunner::runCheck(const QString &target, bool json) const {
    const auto pkgResult = packageCatalog_.loadInstalledPackages();
    if (!pkgResult.ok()) {
        return {.exitCode = 1, .stderrText = pkgResult.error + QLatin1Char('\n')};
    }

    const auto apps = appDiscovery_.discoverApplications(pkgResult.packages);

    const domain::InstalledApp *matchedApp = nullptr;
    for (const auto &app : apps) {
        if (app.id.compare(target, Qt::CaseInsensitive) == 0 || app.name.compare(target, Qt::CaseInsensitive) == 0) {
            matchedApp = &app;
            break;
        }
    }

    const domain::InstalledPackage *matchedPkg = nullptr;
    const QString lookupPkgName = (matchedApp && !matchedApp->owningPackage.isEmpty()) ? matchedApp->owningPackage : target;
    for (const auto &pkg : pkgResult.packages) {
        if (pkg.name == lookupPkgName) {
            matchedPkg = &pkg;
            break;
        }
    }

    if (!matchedApp && !matchedPkg) {
        return {
            .exitCode = 1,
            .stderrText = QStringLiteral("No installed application or package named '%1'\n").arg(target),
        };
    }

    domain::SingleUpdateResult result;
    if (!matchedPkg) {
        result.packageName = matchedApp->name;
        result.status = domain::SingleUpdateStatus::NotManaged;
        result.message = QStringLiteral("Application is not managed by pacman or AUR");
    } else {
        result = updateCheck_.checkSinglePackageUpdate(*matchedPkg);
    }

    const int exitCode = (result.status == domain::SingleUpdateStatus::CheckFailed) ? 1 : 0;

    if (json) {
        return {.exitCode = exitCode, .stdoutText = JsonSerializer::formatDocument(JsonSerializer::toJson(result))};
    }

    switch (result.status) {
    case domain::SingleUpdateStatus::UpToDate:
        return {
            .exitCode = 0,
            .stdoutText = QStringLiteral("%1 (%2) is up to date.\n").arg(result.packageName, result.currentVersion),
        };
    case domain::SingleUpdateStatus::UpdateAvailable:
        return {
            .exitCode = 0,
            .stdoutText = QStringLiteral("%1\t%2 -> %3\t[%4]\n")
                              .arg(result.packageName, result.currentVersion, result.targetVersion,
                                   JsonSerializer::toString(result.source)),
        };
    case domain::SingleUpdateStatus::NotInRepository:
    case domain::SingleUpdateStatus::NotManaged:
        return {.exitCode = 0, .stdoutText = result.message + QLatin1Char('\n')};
    case domain::SingleUpdateStatus::CheckFailed:
        return {.exitCode = 1, .stderrText = result.message + QLatin1Char('\n')};
    }
    return {.exitCode = 1, .stderrText = QStringLiteral("Unexpected update check status\n")};
}

CliOutput CliRunner::runInspect(const QString &target, bool json) const {
    const auto pkgResult = packageCatalog_.loadInstalledPackages();
    if (!pkgResult.ok()) {
        return {.exitCode = 1, .stderrText = pkgResult.error + QLatin1Char('\n')};
    }

    const auto apps = appDiscovery_.discoverApplications(pkgResult.packages);

    const domain::InstalledApp *matchedApp = nullptr;
    for (const auto &app : apps) {
        if (app.id.compare(target, Qt::CaseInsensitive) == 0 || app.name.compare(target, Qt::CaseInsensitive) == 0) {
            matchedApp = &app;
            break;
        }
    }

    const domain::InstalledPackage *matchedPkg = nullptr;
    const QString lookupPkgName = (matchedApp && !matchedApp->owningPackage.isEmpty()) ? matchedApp->owningPackage : target;
    for (const auto &pkg : pkgResult.packages) {
        if (pkg.name == lookupPkgName) {
            matchedPkg = &pkg;
            break;
        }
    }

    if (!matchedApp && !matchedPkg) {
        return {
            .exitCode = 1,
            .stderrText = QStringLiteral("No installed application or package named '%1'\n").arg(target),
        };
    }

    domain::RemovalPlan plan;
    if (matchedApp && matchedApp->sourceKind == domain::AppSourceKind::OmarchyWebApp) {
        plan = removalAnalyzer_.analyzeWebAppRemoval(*matchedApp);
    } else if (matchedPkg) {
        plan = removalAnalyzer_.analyzePackageRemoval(matchedPkg->name, apps);
    } else {
        plan.targetName = matchedApp->name;
        plan.targetKind = domain::RemovalTargetKind::WebApp;
        plan.blocked = true;
        plan.blockReason = QStringLiteral("Local .desktop entry is not managed by pacman or Omarchy web apps");
    }

    if (json) {
        QJsonObject root;
        root.insert(QStringLiteral("kind"), matchedApp ? QStringLiteral("application") : QStringLiteral("package"));
        if (matchedApp) {
            root.insert(QStringLiteral("application"), JsonSerializer::toJson(*matchedApp));
        }
        if (matchedPkg) {
            root.insert(QStringLiteral("package"), JsonSerializer::toJson(*matchedPkg));
        }
        root.insert(QStringLiteral("removal_plan"), JsonSerializer::toJson(plan));
        return {.exitCode = 0, .stdoutText = JsonSerializer::formatDocument(root)};
    }

    QString out;
    if (matchedApp) {
        out += QStringLiteral("Application: %1 (%2)\n")
                   .arg(matchedApp->name, JsonSerializer::toString(matchedApp->sourceKind));
        if (!matchedApp->desktopFilePath.isEmpty()) {
            out += QStringLiteral("Launcher:    %1\n").arg(matchedApp->desktopFilePath);
        }
    }
    if (matchedPkg) {
        out += QStringLiteral("Package:     %1 %2 [%3]\n")
                   .arg(matchedPkg->name, matchedPkg->version, JsonSerializer::toString(matchedPkg->repository));
        out += QStringLiteral("Size:        %1\n").arg(formatBytes(matchedPkg->installedBytes));
        if (!matchedPkg->description.isEmpty()) {
            out += QStringLiteral("Description: %1\n").arg(matchedPkg->description);
        }
    }
    if (plan.blocked) {
        out += QStringLiteral("Removal:     Blocked (%1)\n").arg(plan.blockReason);
    } else {
        out += QStringLiteral("Removal:     Safe (reclaims %1)\n").arg(formatBytes(plan.reclaimedBytes));
    }
    return {.exitCode = 0, .stdoutText = out};
}

} // namespace oma::cli
