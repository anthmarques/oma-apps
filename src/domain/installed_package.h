#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

namespace oma::domain {

enum class PackageRepoKind {
    Official,
    Aur,
    Local,
};

enum class InstallReason {
    Explicit,
    Dependency,
};

struct InstalledPackage {
    QString name = {};
    QString version = {};
    QString description = {};
    QString url = {};
    PackageRepoKind repository = PackageRepoKind::Official;
    InstallReason installReason = InstallReason::Explicit;
    bool isOrphan = false;
    qint64 installedBytes = 0;
    QDateTime installDate = {};
    QStringList requiredBy = {};
    QStringList optionalFor = {};
    QString availableVersion = {};

    bool hasUpdate() const { return !availableVersion.isEmpty(); }
    bool operator==(const InstalledPackage &) const = default;
};

} // namespace oma::domain
