#pragma once

#include "domain/operation_result.h"
#include "infra/i_privilege_runner.h"
#include "infra/i_process_runner.h"
#include "infra/i_terminal_launcher.h"

#include <QString>
#include <atomic>

namespace oma::services {

// Serialized, Arch-safe package mutation service.
// Executes confirmed removals (`pacman -Rns`) and full Official + AUR updates
// (`pacman -Syu` followed by `yay -Sua`) via pkexec with live log streaming
// and interactive terminal fallback on conflicts.
class PackageMutationService {
public:
    PackageMutationService(infra::IPrivilegeRunner &privilegeRunner, infra::IProcessRunner &processRunner,
                           infra::ITerminalLauncher &terminalLauncher,
                           QString pacmanLockPath = QStringLiteral("/var/lib/pacman/db.lck"));

    bool isBusy() const { return busy_.load(); }

    domain::OperationResult removePackage(const QString &packageName,
                                          infra::IProcessRunner::OutputCallback onChunk = nullptr);

    domain::OperationResult updateSystemAndAur(infra::IProcessRunner::OutputCallback onChunk = nullptr);

    domain::OperationResult updateAurPackage(const QString &packageName,
                                             infra::IProcessRunner::OutputCallback onChunk = nullptr);

    bool openTerminalFallbackForUpdate(QString *errorOut = nullptr) const;
    bool openTerminalFallbackForAurUpdate(const QString &packageName, QString *errorOut = nullptr) const;
    bool openTerminalFallbackForRemoval(const QString &packageName, QString *errorOut = nullptr) const;

    // Pure validation and diagnostic helpers exposed for unit testing.
    static bool isValidPackageName(const QString &packageName);
    static bool detectTerminalFallbackNeeded(const QString &combinedOutput);

private:
    bool tryAcquireBusy();
    void releaseBusy();
    bool isDatabaseLocked() const;

    infra::IPrivilegeRunner &privilegeRunner_;
    infra::IProcessRunner &processRunner_;
    infra::ITerminalLauncher &terminalLauncher_;
    QString pacmanLockPath_;
    std::atomic<bool> busy_{false};
};

} // namespace oma::services
