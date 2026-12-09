#include "services/update_check_service.h"

#include "services/package_mutation_service.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace oma::services {

UpdateCheckService::UpdateCheckService(infra::IProcessRunner &runner) : runner_(runner) {}

QString UpdateCheckService::stripAnsi(const QString &text) {
    static const QRegularExpression ansiRe(QStringLiteral("\\x1B\\[[0-9;]*[A-Za-z]"));
    QString clean = text;
    clean.remove(ansiRe);
    return clean;
}

QVector<domain::UpdateCandidate> UpdateCheckService::parseUpdateLines(const QString &output,
                                                                      domain::UpdateSource source) {
    // Format: "<package> <currentVersion> -> <targetVersion>"
    static const QRegularExpression re(QStringLiteral("^\\s*(\\S+)\\s+(\\S+)\\s+->\\s+(\\S+)\\s*$"));
    QVector<domain::UpdateCandidate> candidates;

    const QString cleaned = stripAnsi(output);
    for (QString line : cleaned.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QRegularExpressionMatch match = re.match(line);
        if (match.hasMatch()) {
            candidates.push_back(domain::UpdateCandidate{
                .packageName = match.captured(1),
                .currentVersion = match.captured(2),
                .targetVersion = match.captured(3),
                .source = source,
            });
        }
    }
    return candidates;
}

QString UpdateCheckService::parseRemoteVersionFromInfo(const QString &infoOutput) {
    static const QRegularExpression re(QStringLiteral("^Version\\s*:\\s*(\\S+)\\s*$"));
    const QString cleaned = stripAnsi(infoOutput);
    for (QString line : cleaned.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.endsWith(QLatin1Char('\r'))) {
            line.chop(1);
        }
        const QRegularExpressionMatch match = re.match(line.trimmed());
        if (match.hasMatch()) {
            return match.captured(1);
        }
    }
    return {};
}

UpdateCheckResult UpdateCheckService::checkUpdates() const {
    UpdateCheckResult result;
    QSet<QString> seenPackages;

    // 1. Official repository updates via `checkupdates --nocolor`.
    if (!runner_.commandExists(QStringLiteral("checkupdates"))) {
        result.error = QStringLiteral("checkupdates is not installed (install pacman-contrib)");
    } else {
        const infra::ProcessOutput officialOut = runner_.run({
            .program = QStringLiteral("checkupdates"),
            .arguments = {QStringLiteral("--nocolor")},
            .timeoutMs = 60000,
        });
        if (!officialOut.started) {
            result.error = officialOut.spawnError.isEmpty() ? QStringLiteral("Failed to start checkupdates")
                                                            : officialOut.spawnError;
        } else if (officialOut.timedOut) {
            result.error = QStringLiteral("Timed out while checking for official updates");
        } else if (officialOut.exitCode == 0) {
            result.officialChecked = true;
            for (const auto &item : parseUpdateLines(officialOut.standardOutput, domain::UpdateSource::Official)) {
                if (!seenPackages.contains(item.packageName)) {
                    seenPackages.insert(item.packageName);
                    result.updates.push_back(item);
                }
            }
        } else if (officialOut.exitCode == 2) {
            // checkupdates exits with 2 when the system is already up to date.
            result.officialChecked = true;
        } else {
            result.error = officialOut.standardError.trimmed().isEmpty()
                ? QStringLiteral("checkupdates failed with exit code %1").arg(officialOut.exitCode)
                : officialOut.standardError.trimmed();
        }
    }

    // 2. AUR updates via `yay -Qua --color never` (optional / non-fatal if absent or offline).
    if (!runner_.commandExists(QStringLiteral("yay"))) {
        result.warnings << QStringLiteral("yay is not installed; skipping AUR update check");
    } else {
        const infra::ProcessOutput aurOut = runner_.run({
            .program = QStringLiteral("yay"),
            .arguments = {QStringLiteral("-Qua"), QStringLiteral("--color"), QStringLiteral("never")},
            .timeoutMs = 60000,
        });
        if (!aurOut.started || aurOut.timedOut) {
            result.warnings << QStringLiteral("AUR update check did not complete");
        } else if (aurOut.exitCode == 0) {
            result.aurChecked = true;
            for (const auto &item : parseUpdateLines(aurOut.standardOutput, domain::UpdateSource::Aur)) {
                if (!seenPackages.contains(item.packageName)) {
                    seenPackages.insert(item.packageName);
                    result.updates.push_back(item);
                }
            }
        } else if (aurOut.exitCode == 1 && aurOut.standardError.trimmed().isEmpty()) {
            // yay -Qua exits with 1 and empty stderr when no AUR updates are available.
            result.aurChecked = true;
        } else {
            const QString detail = stripAnsi(aurOut.standardError).trimmed();
            result.warnings << (detail.isEmpty() ? QStringLiteral("AUR update check failed") : detail);
        }
    }

    std::sort(result.updates.begin(), result.updates.end(),
              [](const domain::UpdateCandidate &a, const domain::UpdateCandidate &b) {
                  return a.packageName.compare(b.packageName, Qt::CaseInsensitive) < 0;
              });

    return result;
}

domain::SingleUpdateResult UpdateCheckService::checkSinglePackageUpdate(
    const domain::InstalledPackage &pkg, QVector<domain::UpdateCandidate> *discoveredOfficialUpdates) const {
    domain::SingleUpdateResult res;
    res.packageName = pkg.name;
    res.currentVersion = pkg.version;
    res.source = (pkg.repository == domain::PackageRepoKind::Aur) ? domain::UpdateSource::Aur
                                                                  : domain::UpdateSource::Official;

    if (!PackageMutationService::isValidPackageName(pkg.name)) {
        res.status = domain::SingleUpdateStatus::CheckFailed;
        res.message = QStringLiteral("Invalid package name: %1").arg(pkg.name);
        return res;
    }

    // AUR / foreign package: fast single-package metadata query via `yay -Si --aur`.
    if (pkg.repository == domain::PackageRepoKind::Aur) {
        if (!runner_.commandExists(QStringLiteral("yay"))) {
            res.status = domain::SingleUpdateStatus::CheckFailed;
            res.message = QStringLiteral("yay is not installed");
            return res;
        }

        const infra::ProcessOutput infoOut = runner_.run({
            .program = QStringLiteral("yay"),
            .arguments = {QStringLiteral("-Si"), QStringLiteral("--aur"), QStringLiteral("--color"),
                          QStringLiteral("never"), pkg.name},
            .timeoutMs = 30000,
        });

        if (!infoOut.started || infoOut.timedOut) {
            res.status = domain::SingleUpdateStatus::CheckFailed;
            res.message = infoOut.timedOut ? QStringLiteral("Timed out while querying AUR")
                                           : QStringLiteral("Failed to start yay");
            return res;
        }

        const QString remoteVersion = parseRemoteVersionFromInfo(infoOut.standardOutput);
        if (infoOut.exitCode != 0 || remoteVersion.isEmpty()) {
            const QString combined = stripAnsi(infoOut.standardError + QLatin1Char(' ') + infoOut.standardOutput);
            if (combined.contains(QStringLiteral("was not found"), Qt::CaseInsensitive)
                || combined.contains(QStringLiteral("could not find"), Qt::CaseInsensitive)
                || (infoOut.exitCode == 0 && remoteVersion.isEmpty())) {
                res.status = domain::SingleUpdateStatus::NotInRepository;
                res.message = QStringLiteral("Package is installed locally and not indexed in AUR");
                return res;
            }
            const QString detail = stripAnsi(infoOut.standardError).trimmed();
            res.status = domain::SingleUpdateStatus::CheckFailed;
            res.message = detail.isEmpty() ? QStringLiteral("AUR query failed") : detail;
            return res;
        }

        if (remoteVersion == pkg.version) {
            res.status = domain::SingleUpdateStatus::UpToDate;
            return res;
        }

        bool isNewer = true;
        if (runner_.commandExists(QStringLiteral("vercmp"))) {
            const infra::ProcessOutput cmpOut = runner_.run({
                .program = QStringLiteral("vercmp"),
                .arguments = {pkg.version, remoteVersion},
                .timeoutMs = 5000,
            });
            if (cmpOut.started && cmpOut.exitCode == 0) {
                bool ok = false;
                const int cmp = cmpOut.standardOutput.trimmed().toInt(&ok);
                if (ok) {
                    isNewer = (cmp < 0);
                }
            }
        }

        if (isNewer) {
            res.status = domain::SingleUpdateStatus::UpdateAvailable;
            res.targetVersion = remoteVersion;
        } else {
            res.status = domain::SingleUpdateStatus::UpToDate;
        }
        return res;
    }

    // Official repository package: use checkupdates (temp DB, never mutates /var/lib/pacman/sync).
    if (!runner_.commandExists(QStringLiteral("checkupdates"))) {
        res.status = domain::SingleUpdateStatus::CheckFailed;
        res.message = QStringLiteral("checkupdates is not installed (install pacman-contrib)");
        return res;
    }

    const infra::ProcessOutput officialOut = runner_.run({
        .program = QStringLiteral("checkupdates"),
        .arguments = {QStringLiteral("--nocolor")},
        .timeoutMs = 60000,
    });
    if (!officialOut.started) {
        res.status = domain::SingleUpdateStatus::CheckFailed;
        res.message = officialOut.spawnError.isEmpty() ? QStringLiteral("Failed to start checkupdates")
                                                       : officialOut.spawnError;
        return res;
    }
    if (officialOut.timedOut) {
        res.status = domain::SingleUpdateStatus::CheckFailed;
        res.message = QStringLiteral("Timed out while checking for official updates");
        return res;
    }
    if (officialOut.exitCode == 2) {
        if (discoveredOfficialUpdates) {
            discoveredOfficialUpdates->clear();
        }
        res.status = domain::SingleUpdateStatus::UpToDate;
        return res;
    }
    if (officialOut.exitCode != 0) {
        res.status = domain::SingleUpdateStatus::CheckFailed;
        const QString err = officialOut.standardError.trimmed();
        res.message = err.isEmpty() ? QStringLiteral("checkupdates failed with exit code %1").arg(officialOut.exitCode)
                                    : err;
        return res;
    }

    const auto updates = parseUpdateLines(officialOut.standardOutput, domain::UpdateSource::Official);
    if (discoveredOfficialUpdates) {
        *discoveredOfficialUpdates = updates;
    }
    for (const auto &u : updates) {
        if (u.packageName == pkg.name) {
            res.status = domain::SingleUpdateStatus::UpdateAvailable;
            res.targetVersion = u.targetVersion;
            return res;
        }
    }

    res.status = domain::SingleUpdateStatus::UpToDate;
    return res;
}

} // namespace oma::services
