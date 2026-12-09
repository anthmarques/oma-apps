#include "infra/desktop_app_launcher.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace oma::infra {

bool DesktopAppLauncher::isAvailable() const {
    return !QStandardPaths::findExecutable(QStringLiteral("gio")).isEmpty();
}

bool DesktopAppLauncher::launchDesktopFile(const QString &desktopFilePath, QString *errorOut) {
    if (desktopFilePath.trimmed().isEmpty() || !QFileInfo::exists(desktopFilePath)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Application launcher file not found: %1").arg(desktopFilePath);
        }
        return false;
    }

    const QString gio = QStandardPaths::findExecutable(QStringLiteral("gio"));
    if (gio.isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("gio is not installed; cannot launch desktop applications");
        }
        return false;
    }

    // Wrap with uwsm-app on Omarchy so launched apps run in their own systemd
    // scope and outlive oma-apps cleanly.
    const QString uwsm = QStandardPaths::findExecutable(QStringLiteral("uwsm-app"));
    if (!uwsm.isEmpty()) {
        if (QProcess::startDetached(uwsm, {QStringLiteral("--"), gio, QStringLiteral("launch"), desktopFilePath})) {
            return true;
        }
    }

    if (QProcess::startDetached(gio, {QStringLiteral("launch"), desktopFilePath})) {
        return true;
    }

    if (errorOut) {
        *errorOut = QStringLiteral("Failed to launch application from %1").arg(desktopFilePath);
    }
    return false;
}

} // namespace oma::infra
