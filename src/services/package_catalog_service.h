#pragma once

#include "domain/installed_package.h"
#include "infra/i_process_runner.h"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace oma::services {

struct PackageCatalogResult {
    QVector<domain::InstalledPackage> packages;
    QString error;

    bool ok() const { return error.isEmpty(); }
};

// Queries installed Arch/AUR packages and file-to-package ownership via pacman.
class PackageCatalogService {
public:
    explicit PackageCatalogService(infra::IProcessRunner &runner);

    PackageCatalogResult loadInstalledPackages() const;
    QHash<QString, QString> resolveFileOwners(const QStringList &filePaths) const;

    // Pure parsers exposed for deterministic unit testing.
    static QVector<domain::InstalledPackage> parsePacmanQi(const QString &output);
    static qint64 parseSizeBytes(const QString &sizeText);
    static QDateTime parseInstallDate(const QString &dateText);
    static QSet<QString> parseNameList(const QString &output);
    static QHash<QString, QString> parseFileOwners(const QString &output);

private:
    infra::IProcessRunner &runner_;
};

} // namespace oma::services
