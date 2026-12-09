#pragma once

#include <QString>
#include <QStringList>

namespace oma::domain {

enum class RemovalTargetKind {
    Package,
    WebApp,
};

struct RemovalPlan {
    QString targetName = {};
    QString displayName = {};
    RemovalTargetKind targetKind = RemovalTargetKind::Package;
    QStringList packagesToRemove = {};
    QStringList affectedApps = {};
    QStringList reverseDependencies = {};
    qint64 reclaimedBytes = 0;
    QStringList warnings = {};
    bool blocked = false;
    QString blockReason = {};

    bool operator==(const RemovalPlan &) const = default;
};

} // namespace oma::domain
