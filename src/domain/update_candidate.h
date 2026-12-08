#pragma once

#include <QString>

namespace oma::domain {

enum class UpdateSource {
    Official,
    Aur,
};

struct UpdateCandidate {
    QString packageName = {};
    QString currentVersion = {};
    QString targetVersion = {};
    UpdateSource source = UpdateSource::Official;

    bool operator==(const UpdateCandidate &) const = default;
};

} // namespace oma::domain
