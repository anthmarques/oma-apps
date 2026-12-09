#pragma once

#include "domain/installed_package.h"
#include "domain/single_update_result.h"
#include "domain/update_candidate.h"
#include "infra/i_process_runner.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace oma::services {

struct UpdateCheckResult {
    QVector<domain::UpdateCandidate> updates;
    bool officialChecked = false;
    bool aurChecked = false;
    QStringList warnings;
    QString error;

    bool ok() const { return error.isEmpty(); }
};

// Checks pending official repository updates (`checkupdates`) and AUR updates
// (`yay`) without mutating the system package database.
class UpdateCheckService {
public:
    explicit UpdateCheckService(infra::IProcessRunner &runner);

    UpdateCheckResult checkUpdates() const;

    // Checks a single installed package for updates. For official packages,
    // optionally returns all discovered official updates via `discoveredOfficialUpdates`
    // so callers can opportunistically refresh cached official update badges.
    domain::SingleUpdateResult checkSinglePackageUpdate(
        const domain::InstalledPackage &pkg,
        QVector<domain::UpdateCandidate> *discoveredOfficialUpdates = nullptr) const;

    // Pure parsers exposed for deterministic unit testing.
    static QString stripAnsi(const QString &text);
    static QVector<domain::UpdateCandidate> parseUpdateLines(const QString &output, domain::UpdateSource source);
    static QString parseRemoteVersionFromInfo(const QString &infoOutput);

private:
    infra::IProcessRunner &runner_;
};

} // namespace oma::services
