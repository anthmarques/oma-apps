#include "infra/package_system_watcher.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace oma::infra {

PackageSystemWatcher::PackageSystemWatcher(QString pacmanLocalDir, QStringList applicationDirs, int debounceMs,
                                           QObject *parent)
    : IFilesystemWatcher(parent),
      pacmanLocalDir_(pacmanLocalDir.isEmpty() ? defaultPacmanLocalDir() : std::move(pacmanLocalDir)),
      applicationDirs_(applicationDirs.isEmpty() ? defaultApplicationDirs() : std::move(applicationDirs)) {
    packagesDebounce_.setSingleShot(true);
    packagesDebounce_.setInterval(debounceMs);
    appsDebounce_.setSingleShot(true);
    appsDebounce_.setInterval(debounceMs);

    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, &PackageSystemWatcher::onDirectoryChanged);
    connect(&packagesDebounce_, &QTimer::timeout, this, &IFilesystemWatcher::packagesChanged);
    connect(&appsDebounce_, &QTimer::timeout, this, &IFilesystemWatcher::applicationsChanged);
}

QString PackageSystemWatcher::defaultPacmanLocalDir() {
    return QStringLiteral("/var/lib/pacman/local");
}

QStringList PackageSystemWatcher::defaultApplicationDirs() {
    QStringList dirs;
    const QString userData = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (!userData.isEmpty()) {
        dirs << QDir(userData).filePath(QStringLiteral("applications"));
    }
    dirs << QStringLiteral("/usr/share/applications");
    return dirs;
}

void PackageSystemWatcher::start() {
    if (running_)
        return;
    running_ = true;
    armWatches();
}

void PackageSystemWatcher::stop() {
    if (!running_)
        return;
    running_ = false;
    packagesDebounce_.stop();
    appsDebounce_.stop();
    if (const QStringList watched = watcher_.directories(); !watched.isEmpty()) {
        watcher_.removePaths(watched);
    }
    pacmanWatchedPaths_.clear();
    appWatchedPaths_.clear();
}

void PackageSystemWatcher::armWatches() {
    if (!running_)
        return;

    QSet<QString> nextPacmanPaths;
    if (const QString p = nearestExistingDir(pacmanLocalDir_); !p.isEmpty()) {
        nextPacmanPaths.insert(p);
    }

    QSet<QString> nextAppPaths;
    for (const QString &dir : applicationDirs_) {
        if (const QString p = nearestExistingDir(dir); !p.isEmpty()) {
            nextAppPaths.insert(p);
        }
    }

    const QSet<QString> desired = nextPacmanPaths | nextAppPaths;
    const QStringList current = watcher_.directories();
    const QSet<QString> currentSet(current.begin(), current.end());

    const QSet<QString> toRemove = currentSet - desired;
    if (!toRemove.isEmpty()) {
        watcher_.removePaths(toRemove.values());
    }
    const QSet<QString> toAdd = desired - currentSet;
    if (!toAdd.isEmpty()) {
        watcher_.addPaths(toAdd.values());
    }

    pacmanWatchedPaths_ = nextPacmanPaths;
    appWatchedPaths_ = nextAppPaths;
}

void PackageSystemWatcher::onDirectoryChanged(const QString &path) {
    if (!running_)
        return;

    const bool isPacmanEvent = pacmanWatchedPaths_.contains(path);
    const bool isAppEvent = appWatchedPaths_.contains(path);

    // Re-arm in case a previously missing directory (such as
    // ~/.local/share/applications) was just created.
    armWatches();

    if (isPacmanEvent) {
        packagesDebounce_.start();
    }
    if (isAppEvent) {
        appsDebounce_.start();
    }
}

QString PackageSystemWatcher::nearestExistingDir(const QString &path) {
    if (path.isEmpty())
        return {};
    QString candidate = QDir::cleanPath(path);
    while (!candidate.isEmpty()) {
        const QFileInfo info(candidate);
        if (info.exists() && info.isDir()) {
            return info.absoluteFilePath();
        }
        const QString parent = QFileInfo(candidate).path();
        if (parent == candidate)
            break;
        candidate = parent;
    }
    return {};
}

} // namespace oma::infra
