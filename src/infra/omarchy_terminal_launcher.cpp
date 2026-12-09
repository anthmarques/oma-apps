#include "infra/omarchy_terminal_launcher.h"

#include <QProcess>
#include <QStandardPaths>

namespace oma::infra {

namespace {

constexpr auto kOmarchyFloatingTerminal = "omarchy-launch-floating-terminal-with-presentation";
constexpr auto kXdgTerminalExec = "xdg-terminal-exec";

} // namespace

bool OmarchyTerminalLauncher::isAvailable() const {
    return !QStandardPaths::findExecutable(QString::fromLatin1(kOmarchyFloatingTerminal)).isEmpty()
        || !QStandardPaths::findExecutable(QString::fromLatin1(kXdgTerminalExec)).isEmpty();
}

bool OmarchyTerminalLauncher::launchInteractiveCommand(const QString &shellCommand, QString *errorOut) {
    if (shellCommand.trimmed().isEmpty()) {
        if (errorOut) {
            *errorOut = QStringLiteral("Cannot launch terminal with an empty command");
        }
        return false;
    }

    if (const QString omarchyLauncher = QStandardPaths::findExecutable(QString::fromLatin1(kOmarchyFloatingTerminal));
        !omarchyLauncher.isEmpty()) {
        if (QProcess::startDetached(omarchyLauncher, {shellCommand})) {
            return true;
        }
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to launch %1").arg(omarchyLauncher);
        }
        return false;
    }

    if (const QString xdgLauncher = QStandardPaths::findExecutable(QString::fromLatin1(kXdgTerminalExec));
        !xdgLauncher.isEmpty()) {
        if (QProcess::startDetached(xdgLauncher, {QStringLiteral("-e"), QStringLiteral("bash"), QStringLiteral("-c"),
                                                  shellCommand})) {
            return true;
        }
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to launch %1").arg(xdgLauncher);
        }
        return false;
    }

    if (errorOut) {
        *errorOut = QStringLiteral("No supported terminal launcher found");
    }
    return false;
}

} // namespace oma::infra
