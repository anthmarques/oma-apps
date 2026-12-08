#pragma once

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
// (`yay -Qua`) without mutating the system package database.
class UpdateCheckService {
public:
    explicit UpdateCheckService(infra::IProcessRunner &runner);

    UpdateCheckResult checkUpdates() const;

    // Pure parser exposed for deterministic unit testing.
    static QVector<domain::UpdateCandidate> parseUpdateLines(const QString &output, domain::UpdateSource source);

private:
    infra::IProcessRunner &runner_;
};

} // namespace oma::services
