#include "services/update_check_service.h"

#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace oma::services {

UpdateCheckService::UpdateCheckService(infra::IProcessRunner &runner) : runner_(runner) {}

QVector<domain::UpdateCandidate> UpdateCheckService::parseUpdateLines(const QString &output,
                                                                      domain::UpdateSource source) {
    // Format: "<package> <currentVersion> -> <targetVersion>"
    static const QRegularExpression re(QStringLiteral("^\\s*(\\S+)\\s+(\\S+)\\s+->\\s+(\\S+)\\s*$"));
    QVector<domain::UpdateCandidate> candidates;

    for (QString line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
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

    // 2. AUR updates via `yay -Qua --nocolor` (optional / non-fatal if absent or offline).
    if (!runner_.commandExists(QStringLiteral("yay"))) {
        result.warnings << QStringLiteral("yay is not installed; skipping AUR update check");
    } else {
        const infra::ProcessOutput aurOut = runner_.run({
            .program = QStringLiteral("yay"),
            .arguments = {QStringLiteral("-Qua"), QStringLiteral("--nocolor")},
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
            const QString detail = aurOut.standardError.trimmed();
            result.warnings << (detail.isEmpty() ? QStringLiteral("AUR update check failed") : detail);
        }
    }

    std::sort(result.updates.begin(), result.updates.end(),
              [](const domain::UpdateCandidate &a, const domain::UpdateCandidate &b) {
                  return a.packageName.compare(b.packageName, Qt::CaseInsensitive) < 0;
              });

    return result;
}

} // namespace oma::services
