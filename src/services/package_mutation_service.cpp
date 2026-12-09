#include "services/package_mutation_service.h"

#include "services/package_catalog_service.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace oma::services {

namespace {

class BusyGuard {
public:
    explicit BusyGuard(std::atomic<bool> &flag) : flag_(flag) {}
    ~BusyGuard() { flag_.store(false); }

    BusyGuard(const BusyGuard &) = delete;
    BusyGuard &operator=(const BusyGuard &) = delete;

private:
    std::atomic<bool> &flag_;
};

QString combineStreams(const infra::ProcessOutput &out) {
    if (out.standardOutput.isEmpty()) {
        return out.standardError;
    }
    if (out.standardError.isEmpty()) {
        return out.standardOutput;
    }
    if (out.standardOutput.endsWith(QLatin1Char('\n'))) {
        return out.standardOutput + out.standardError;
    }
    return out.standardOutput + QLatin1Char('\n') + out.standardError;
}

QString firstMeaningfulErrorLine(const QString &stderrText, const QString &fallback) {
    for (const QString &line : stderrText.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            return trimmed;
        }
    }
    return fallback;
}

} // namespace

PackageMutationService::PackageMutationService(infra::IPrivilegeRunner &privilegeRunner,
                                               infra::IProcessRunner &processRunner,
                                               infra::ITerminalLauncher &terminalLauncher, QString pacmanLockPath)
    : privilegeRunner_(privilegeRunner),
      processRunner_(processRunner),
      terminalLauncher_(terminalLauncher),
      pacmanLockPath_(std::move(pacmanLockPath)) {}

bool PackageMutationService::isValidPackageName(const QString &packageName) {
    // Arch PKGBUILD spec: lowercase/alphanumeric plus @ . _ + - and never starting with '-'.
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9@._+][A-Za-z0-9@._+-]*$"));
    return !packageName.isEmpty() && re.match(packageName).hasMatch();
}

bool PackageMutationService::detectTerminalFallbackNeeded(const QString &combinedOutput) {
    static const QStringList kConflictMarkers{
        QStringLiteral("are in conflict"),
        QStringLiteral("exists in filesystem"),
        QStringLiteral("Replace "),
        QStringLiteral("could not satisfy dependencies"),
        QStringLiteral("unresolvable package conflicts"),
        QStringLiteral("failed to commit transaction"),
        QStringLiteral("manual intervention"),
        QStringLiteral("import PGP key"),
    };
    for (const QString &marker : kConflictMarkers) {
        if (combinedOutput.contains(marker, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

bool PackageMutationService::tryAcquireBusy() {
    bool expected = false;
    return busy_.compare_exchange_strong(expected, true);
}

void PackageMutationService::releaseBusy() {
    busy_.store(false);
}

bool PackageMutationService::isDatabaseLocked() const {
    return !pacmanLockPath_.isEmpty() && QFileInfo::exists(pacmanLockPath_);
}

domain::OperationResult PackageMutationService::removePackage(const QString &packageName,
                                                              infra::IProcessRunner::OutputCallback onChunk) {
    if (!isValidPackageName(packageName)) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Invalid package name: %1").arg(packageName),
        };
    }

    if (!tryAcquireBusy()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Another package operation is already running"),
        };
    }
    BusyGuard guard(busy_);

    if (isDatabaseLocked()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Pacman database is locked (%1). Wait for the other operation to finish.")
                                .arg(pacmanLockPath_),
        };
    }

    if (!privilegeRunner_.isAvailable()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("pkexec is not available for privileged package operations"),
            .requiresTerminalFallback = terminalLauncher_.isAvailable(),
        };
    }

    const infra::ProcessOutput out = privilegeRunner_.runPrivileged(
        {
            .program = QStringLiteral("pacman"),
            .arguments = {QStringLiteral("-Rns"), QStringLiteral("--noconfirm"), packageName},
            .timeoutMs = 0,
        },
        std::move(onChunk));

    const QString log = combineStreams(out);

    if (!out.started) {
        return {
            .status = domain::OperationStatus::Failed,
            .exitCode = out.exitCode,
            .errorSummary = out.spawnError.isEmpty() ? QStringLiteral("Failed to launch pkexec") : out.spawnError,
            .outputLog = log,
        };
    }

    if (infra::IPrivilegeRunner::isCancelledExitCode(out.exitCode)) {
        return {
            .status = domain::OperationStatus::Cancelled,
            .exitCode = out.exitCode,
            .errorSummary = QStringLiteral("Authentication cancelled"),
            .outputLog = log,
        };
    }

    if (out.exitCode != 0) {
        return {
            .status = domain::OperationStatus::Failed,
            .exitCode = out.exitCode,
            .errorSummary = firstMeaningfulErrorLine(
                out.standardError, QStringLiteral("Failed to remove %1 (exit code %2)").arg(packageName).arg(out.exitCode)),
            .outputLog = log,
            .requiresTerminalFallback = detectTerminalFallbackNeeded(log),
        };
    }

    return {
        .status = domain::OperationStatus::Succeeded,
        .exitCode = 0,
        .outputLog = log,
    };
}

domain::OperationResult PackageMutationService::updateSystemAndAur(infra::IProcessRunner::OutputCallback onChunk) {
    if (!tryAcquireBusy()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Another package operation is already running"),
        };
    }
    BusyGuard guard(busy_);

    if (isDatabaseLocked()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Pacman database is locked (%1). Wait for the other operation to finish.")
                                .arg(pacmanLockPath_),
        };
    }

    if (!privilegeRunner_.isAvailable()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("pkexec is not available for system updates"),
            .requiresTerminalFallback = terminalLauncher_.isAvailable(),
        };
    }

    // Step 1: Full official Arch repository upgrade (never partial upgrades).
    const infra::ProcessOutput sysOut = privilegeRunner_.runPrivileged(
        {
            .program = QStringLiteral("pacman"),
            .arguments = {QStringLiteral("-Syu"), QStringLiteral("--noconfirm")},
            .timeoutMs = 0,
        },
        onChunk);

    QString combinedLog = combineStreams(sysOut);

    if (!sysOut.started) {
        return {
            .status = domain::OperationStatus::Failed,
            .exitCode = sysOut.exitCode,
            .errorSummary = sysOut.spawnError.isEmpty() ? QStringLiteral("Failed to launch pkexec") : sysOut.spawnError,
            .outputLog = combinedLog,
        };
    }

    if (infra::IPrivilegeRunner::isCancelledExitCode(sysOut.exitCode)) {
        return {
            .status = domain::OperationStatus::Cancelled,
            .exitCode = sysOut.exitCode,
            .errorSummary = QStringLiteral("Authentication cancelled"),
            .outputLog = combinedLog,
        };
    }

    if (sysOut.exitCode != 0) {
        return {
            .status = domain::OperationStatus::Failed,
            .exitCode = sysOut.exitCode,
            .errorSummary = firstMeaningfulErrorLine(
                sysOut.standardError, QStringLiteral("System update failed (exit code %1)").arg(sysOut.exitCode)),
            .outputLog = combinedLog,
            .requiresTerminalFallback = detectTerminalFallbackNeeded(combinedLog),
        };
    }

    // Step 2: Update AUR packages as the unprivileged user if any foreign packages exist.
    const infra::ProcessOutput foreignOut = processRunner_.run({
        .program = QStringLiteral("pacman"),
        .arguments = {QStringLiteral("-Qqm")},
    });
    const bool hasAurPackages = foreignOut.started && foreignOut.exitCode == 0
        && !PackageCatalogService::parseNameList(foreignOut.standardOutput).isEmpty();

    if (hasAurPackages && processRunner_.commandExists(QStringLiteral("yay"))) {
        if (onChunk) {
            onChunk(QStringLiteral("\n--- Updating AUR packages ---\n"));
        }
        if (!combinedLog.isEmpty() && !combinedLog.endsWith(QLatin1Char('\n'))) {
            combinedLog += QLatin1Char('\n');
        }
        combinedLog += QStringLiteral("\n--- Updating AUR packages ---\n");

        // Unset GOROOT and GOBIN (same safeguard as omarchy-update-aur-pkgs) so Go
        // PKGBUILDs do not collide with mise-managed Go toolchains.
        QMap<QString, QString> aurEnv;
        aurEnv.insert(QStringLiteral("GOROOT"), QString());
        aurEnv.insert(QStringLiteral("GOBIN"), QString());

        const infra::ProcessOutput aurOut = processRunner_.run(
            {
                .program = QStringLiteral("yay"),
                .arguments = {QStringLiteral("-Sua"), QStringLiteral("--noconfirm"), QStringLiteral("--cleanafter")},
                .environment = aurEnv,
                .forceCLocale = true,
                .timeoutMs = 0,
            },
            onChunk);

        combinedLog += combineStreams(aurOut);

        if (!aurOut.started || aurOut.exitCode != 0) {
            return {
                .status = domain::OperationStatus::Failed,
                .exitCode = aurOut.exitCode,
                .errorSummary = firstMeaningfulErrorLine(
                    aurOut.standardError, QStringLiteral("AUR update failed (exit code %1)").arg(aurOut.exitCode)),
                .outputLog = combinedLog,
                .requiresTerminalFallback = true,
            };
        }
    }

    return {
        .status = domain::OperationStatus::Succeeded,
        .exitCode = 0,
        .outputLog = combinedLog,
    };
}

domain::OperationResult PackageMutationService::updateAurPackage(const QString &packageName,
                                                                 infra::IProcessRunner::OutputCallback onChunk) {
    if (!isValidPackageName(packageName)) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Invalid package name: %1").arg(packageName),
        };
    }

    if (!tryAcquireBusy()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Another package operation is already running"),
        };
    }
    BusyGuard guard(busy_);

    if (isDatabaseLocked()) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("Pacman database is locked (%1). Wait for the other operation to finish.")
                                .arg(pacmanLockPath_),
        };
    }

    if (!processRunner_.commandExists(QStringLiteral("yay"))) {
        return {
            .status = domain::OperationStatus::Failed,
            .errorSummary = QStringLiteral("yay is not installed; cannot update AUR package"),
        };
    }

    QMap<QString, QString> aurEnv;
    aurEnv.insert(QStringLiteral("GOROOT"), QString());
    aurEnv.insert(QStringLiteral("GOBIN"), QString());

    const infra::ProcessOutput aurOut = processRunner_.run(
        {
            .program = QStringLiteral("yay"),
            .arguments = {QStringLiteral("-S"), QStringLiteral("--aur"), QStringLiteral("--noconfirm"),
                          QStringLiteral("--cleanafter"), packageName},
            .environment = aurEnv,
            .forceCLocale = true,
            .timeoutMs = 0,
        },
        std::move(onChunk));

    const QString log = combineStreams(aurOut);

    if (!aurOut.started || aurOut.exitCode != 0) {
        return {
            .status = domain::OperationStatus::Failed,
            .exitCode = aurOut.exitCode,
            .errorSummary = firstMeaningfulErrorLine(
                aurOut.standardError,
                QStringLiteral("Failed to update AUR package %1 (exit code %2)").arg(packageName).arg(aurOut.exitCode)),
            .outputLog = log,
            .requiresTerminalFallback = true,
        };
    }

    return {
        .status = domain::OperationStatus::Succeeded,
        .exitCode = 0,
        .outputLog = log,
    };
}

bool PackageMutationService::openTerminalFallbackForUpdate(QString *errorOut) const {
    const QString cmd = QStringLiteral(
        "sudo pacman -Syu && (pacman -Qqm >/dev/null 2>&1 && command -v yay >/dev/null 2>&1 && yay -Sua --cleanafter || true)");
    return terminalLauncher_.launchInteractiveCommand(cmd, errorOut);
}

bool PackageMutationService::openTerminalFallbackForAurUpdate(const QString &packageName, QString *errorOut) const {
    if (!isValidPackageName(packageName)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid package name: %1").arg(packageName);
        }
        return false;
    }
    return terminalLauncher_.launchInteractiveCommand(
        QStringLiteral("yay -S --aur --cleanafter ") + packageName, errorOut);
}

bool PackageMutationService::openTerminalFallbackForRemoval(const QString &packageName, QString *errorOut) const {
    if (!isValidPackageName(packageName)) {
        if (errorOut) {
            *errorOut = QStringLiteral("Invalid package name: %1").arg(packageName);
        }
        return false;
    }
    return terminalLauncher_.launchInteractiveCommand(QStringLiteral("sudo pacman -Rns ") + packageName, errorOut);
}

} // namespace oma::services
