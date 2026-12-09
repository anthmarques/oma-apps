#include "services/removal_analyzer_service.h"

#include "services/package_mutation_service.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace oma::services {

RemovalAnalyzerService::RemovalAnalyzerService(infra::IProcessRunner &runner) : runner_(runner) {}

QVector<QPair<QString, qint64>> RemovalAnalyzerService::parseDryRunPackages(const QString &stdoutText) {
    // Format from `pacman -Rsp --print-format "%n %s"`: "<pkgName> <bytes>"
    static const QRegularExpression re(QStringLiteral("^\\s*(\\S+)\\s+([0-9]+)\\s*$"));
    QVector<QPair<QString, qint64>> results;

    for (QString line : stdoutText.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QRegularExpressionMatch match = re.match(line);
        if (match.hasMatch()) {
            results.push_back({match.captured(1), match.captured(2).toLongLong()});
        }
    }
    return results;
}

QStringList RemovalAnalyzerService::parseBlockingReverseDeps(const QString &stderrText) {
    // Format under LC_ALL=C:
    // ":: removing bash breaks dependency 'sh' required by autoconf"
    static const QRegularExpression re(QStringLiteral("breaks dependency '.+' required by (\\S+)"));
    QSet<QString> unique;
    for (QString line : stderrText.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QRegularExpressionMatch match = re.match(line);
        if (match.hasMatch()) {
            unique.insert(match.captured(1));
        }
    }
    QStringList sorted = unique.values();
    std::sort(sorted.begin(), sorted.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return sorted;
}

domain::RemovalPlan RemovalAnalyzerService::analyzePackageRemoval(
    const QString &packageName, const QVector<domain::InstalledApp> &installedApps) const {
    domain::RemovalPlan plan;
    plan.targetName = packageName;
    plan.targetKind = domain::RemovalTargetKind::Package;

    if (!PackageMutationService::isValidPackageName(packageName)) {
        plan.blocked = true;
        plan.blockReason = QStringLiteral("Invalid package name: %1").arg(packageName);
        return plan;
    }

    const infra::ProcessOutput out = runner_.run({
        .program = QStringLiteral("pacman"),
        .arguments = {QStringLiteral("-Rsp"), QStringLiteral("--print-format"), QStringLiteral("%n %s"), packageName},
    });

    if (!out.started) {
        plan.blocked = true;
        plan.blockReason = out.spawnError.isEmpty() ? QStringLiteral("Failed to start pacman") : out.spawnError;
        return plan;
    }
    if (out.timedOut) {
        plan.blocked = true;
        plan.blockReason = QStringLiteral("Timed out while analyzing package removal");
        return plan;
    }

    if (out.exitCode != 0) {
        plan.blocked = true;
        plan.reverseDependencies = parseBlockingReverseDeps(out.standardError);
        if (!plan.reverseDependencies.isEmpty()) {
            plan.blockReason = QStringLiteral("Required by %1 installed package(s)")
                                   .arg(plan.reverseDependencies.size());
        } else {
            const QString err = out.standardError.trimmed();
            plan.blockReason = err.isEmpty()
                ? QStringLiteral("pacman dry-run failed with exit code %1").arg(out.exitCode)
                : err;
        }
        return plan;
    }

    const auto dryRunEntries = parseDryRunPackages(out.standardOutput);
    QSet<QString> packageSet;
    for (const auto &[pkgName, sizeBytes] : dryRunEntries) {
        if (!packageSet.contains(pkgName)) {
            packageSet.insert(pkgName);
            plan.packagesToRemove.push_back(pkgName);
            plan.reclaimedBytes += sizeBytes;
        }
    }

    std::sort(plan.packagesToRemove.begin(), plan.packagesToRemove.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });

    for (const domain::InstalledApp &app : installedApps) {
        if (!app.owningPackage.isEmpty() && packageSet.contains(app.owningPackage)) {
            plan.affectedApps.push_back(app.name);
        }
    }
    std::sort(plan.affectedApps.begin(), plan.affectedApps.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });

    if (plan.packagesToRemove.size() > 1) {
        plan.warnings << QStringLiteral("Will also remove %1 unused dependency package(s).")
                             .arg(plan.packagesToRemove.size() - 1);
    }
    if (plan.affectedApps.size() > 1) {
        plan.warnings << QStringLiteral("This package provides %1 desktop applications: %2.")
                             .arg(plan.affectedApps.size())
                             .arg(plan.affectedApps.join(QStringLiteral(", ")));
    }

    return plan;
}

domain::RemovalPlan RemovalAnalyzerService::analyzeWebAppRemoval(const domain::InstalledApp &app) const {
    domain::RemovalPlan plan;
    plan.targetName = app.name.isEmpty() ? app.id : app.name;
    plan.targetKind = domain::RemovalTargetKind::WebApp;

    if (app.sourceKind != domain::AppSourceKind::OmarchyWebApp) {
        plan.blocked = true;
        plan.blockReason = QStringLiteral("Target is not an Omarchy web application");
        return plan;
    }
    if (app.desktopFilePath.isEmpty()) {
        plan.blocked = true;
        plan.blockReason = QStringLiteral("Web application launcher path is missing");
        return plan;
    }

    plan.affectedApps = {plan.targetName};
    const QFileInfo info(app.desktopFilePath);
    if (info.exists() && info.isFile()) {
        plan.reclaimedBytes = info.size();
    }
    return plan;
}

} // namespace oma::services
