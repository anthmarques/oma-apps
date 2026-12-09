#pragma once

#include "domain/update_candidate.h"

#include <QString>

namespace oma::domain {

enum class SingleUpdateStatus {
    UpToDate,
    UpdateAvailable,
    NotInRepository,
    NotManaged,
    CheckFailed,
};

struct SingleUpdateResult {
    QString packageName = {};
    SingleUpdateStatus status = SingleUpdateStatus::CheckFailed;
    QString currentVersion = {};
    QString targetVersion = {};
    UpdateSource source = UpdateSource::Official;
    QString message = {};

    bool operator==(const SingleUpdateResult &) const = default;
};

} // namespace oma::domain
