#pragma once

#include "infra/i_filesystem_watcher.h"

#include <QFileSystemWatcher>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace oma::infra {

// Watches the pacman local database and XDG application directories via OS
// filesystem events (never polling), debouncing bursts into clean signals.
class PackageSystemWatcher : public IFilesystemWatcher {
    Q_OBJECT

public:
    explicit PackageSystemWatcher(QString pacmanLocalDir = {}, QStringList applicationDirs = {},
                                  int debounceMs = 250, QObject *parent = nullptr);

    void start() override;
    void stop() override;

    static QString defaultPacmanLocalDir();
    static QStringList defaultApplicationDirs();

private slots:
    void onDirectoryChanged(const QString &path);

private:
    void armWatches();
    static QString nearestExistingDir(const QString &path);

    QString pacmanLocalDir_;
    QStringList applicationDirs_;
    QFileSystemWatcher watcher_;
    QTimer packagesDebounce_;
    QTimer appsDebounce_;
    QSet<QString> pacmanWatchedPaths_;
    QSet<QString> appWatchedPaths_;
    bool running_ = false;
};

} // namespace oma::infra
