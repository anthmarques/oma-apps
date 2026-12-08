#include "services/application_discovery_service.h"

#include "infra/package_system_watcher.h"
#include "services/desktop_entry_parser.h"

#include <QDir>
#include <QDirIterator>
#include <QHash>
#include <QSet>
#include <algorithm>

namespace oma::services {

namespace {

// Compute the XDG desktop ID relative to the search root directory
// (e.g., "firefox.desktop" -> "firefox", "sub/app.desktop" -> "sub-app").
QString desktopIdForPath(const QDir &rootDir, const QString &filePath) {
    QString rel = rootDir.relativeFilePath(filePath);
    if (rel.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive)) {
        rel.chop(8);
    }
    rel.replace(QLatin1Char('/'), QLatin1Char('-'));
    return rel;
}

} // namespace

ApplicationDiscoveryService::ApplicationDiscoveryService(PackageCatalogService &packageCatalog,
                                                         QStringList searchDirs)
    : packageCatalog_(packageCatalog),
      searchDirs_(searchDirs.isEmpty() ? infra::PackageSystemWatcher::defaultApplicationDirs()
                                       : std::move(searchDirs)) {}

QVector<domain::InstalledApp> ApplicationDiscoveryService::discoverApplications(
    const QVector<domain::InstalledPackage> &installedPackages, const QString &locale) const {
    QSet<QString> seenDesktopIds;
    QVector<DesktopEntry> visibleEntries;

    // Higher-priority directories (e.g., ~/.local/share/applications) are
    // scanned first so user overrides or Hidden=true shadow system entries.
    for (const QString &dirPath : searchDirs_) {
        const QDir rootDir(dirPath);
        if (!rootDir.exists()) {
            continue;
        }
        QDirIterator it(dirPath, {QStringLiteral("*.desktop")}, QDir::Files, QDirIterator::Subdirectories);
        QStringList filePaths;
        while (it.hasNext()) {
            filePaths << it.next();
        }
        filePaths.sort();

        for (const QString &filePath : filePaths) {
            const QString id = desktopIdForPath(rootDir, filePath);
            if (seenDesktopIds.contains(id)) {
                continue;
            }
            const std::optional<DesktopEntry> parsed = DesktopEntryParser::parseFile(filePath, id, locale);
            if (!parsed.has_value()) {
                continue;
            }
            seenDesktopIds.insert(id);
            if (parsed->isUserVisible()) {
                visibleEntries.push_back(*parsed);
            }
        }
    }

    // Batch-resolve package ownership for non-webapp desktop entries in one query.
    QStringList pathsToQuery;
    pathsToQuery.reserve(visibleEntries.size());
    for (const DesktopEntry &entry : visibleEntries) {
        if (!entry.isOmarchyWebApp) {
            pathsToQuery.push_back(entry.filePath);
        }
    }
    const QHash<QString, QString> fileOwners = packageCatalog_.resolveFileOwners(pathsToQuery);

    // Index installed packages by name for O(1) enrichment.
    QHash<QString, const domain::InstalledPackage *> packageIndex;
    packageIndex.reserve(installedPackages.size());
    for (const domain::InstalledPackage &pkg : installedPackages) {
        packageIndex.insert(pkg.name, &pkg);
    }

    QVector<domain::InstalledApp> apps;
    apps.reserve(visibleEntries.size());

    for (const DesktopEntry &entry : visibleEntries) {
        domain::InstalledApp app;
        app.id = entry.id;
        app.name = entry.name;
        app.genericName = entry.genericName;
        app.comment = entry.comment;
        app.iconName = entry.iconName;
        app.desktopFilePath = entry.filePath;
        app.execCommand = entry.execCommand;
        app.categories = entry.categories;

        if (entry.isOmarchyWebApp) {
            app.sourceKind = domain::AppSourceKind::OmarchyWebApp;
        } else if (const QString owner = fileOwners.value(entry.filePath); !owner.isEmpty()) {
            app.owningPackage = owner;
            if (const domain::InstalledPackage *pkg = packageIndex.value(owner, nullptr)) {
                app.sourceKind = (pkg->repository == domain::PackageRepoKind::Aur)
                    ? domain::AppSourceKind::AurPackage
                    : domain::AppSourceKind::NativePackage;
                app.version = pkg->version;
                app.installedBytes = pkg->installedBytes;
                app.installDate = pkg->installDate;
                app.availableVersion = pkg->availableVersion;
            } else {
                app.sourceKind = domain::AppSourceKind::NativePackage;
            }
        } else {
            app.sourceKind = domain::AppSourceKind::LocalDesktop;
        }

        apps.push_back(std::move(app));
    }

    std::sort(apps.begin(), apps.end(), [](const domain::InstalledApp &a, const domain::InstalledApp &b) {
        const int cmp = a.name.compare(b.name, Qt::CaseInsensitive);
        return (cmp != 0) ? (cmp < 0) : (a.id.compare(b.id, Qt::CaseInsensitive) < 0);
    });

    return apps;
}

} // namespace oma::services
