#pragma once

#include "domain/installed_app.h"
#include "domain/installed_package.h"
#include "services/package_catalog_service.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace oma::services {

// Scans XDG application directories for desktop and Omarchy web applications
// and enriches native apps with their owning Arch/AUR package metadata.
class ApplicationDiscoveryService {
public:
    explicit ApplicationDiscoveryService(PackageCatalogService &packageCatalog, QStringList searchDirs = {});

    QVector<domain::InstalledApp> discoverApplications(const QVector<domain::InstalledPackage> &installedPackages = {},
                                                       const QString &locale = {}) const;

private:
    PackageCatalogService &packageCatalog_;
    QStringList searchDirs_;
};

} // namespace oma::services
