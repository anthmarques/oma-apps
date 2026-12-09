#pragma once

#include "infra/i_process_runner.h"

#include <QString>
#include <QStringList>

namespace oma::infra {

struct PrivilegedRequest {
    QString program = {};
    QStringList arguments = {};
    // 0 disables timeout (needed for long system upgrades).
    int timeoutMs = 0;
};

// Abstract boundary for running privileged commands (e.g., via Polkit pkexec).
class IPrivilegeRunner {
public:
    virtual ~IPrivilegeRunner() = default;

    virtual ProcessOutput runPrivileged(const PrivilegedRequest &request,
                                        IProcessRunner::OutputCallback onChunk = nullptr) = 0;
    virtual bool isAvailable() const = 0;

    // pkexec exits with 126 when the user dismisses the Polkit auth dialog.
    static bool isCancelledExitCode(int exitCode) { return exitCode == 126; }
};

} // namespace oma::infra
