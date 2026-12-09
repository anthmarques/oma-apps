#pragma once

#include <QString>

namespace oma::infra {

// Abstract boundary for launching an interactive terminal window when a package
// operation requires manual conflict resolution.
class ITerminalLauncher {
public:
    virtual ~ITerminalLauncher() = default;

    virtual bool launchInteractiveCommand(const QString &shellCommand, QString *errorOut = nullptr) = 0;
    virtual bool isAvailable() const = 0;
};

} // namespace oma::infra
