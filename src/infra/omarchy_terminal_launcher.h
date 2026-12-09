#pragma once

#include "infra/i_terminal_launcher.h"

namespace oma::infra {

// Launches Omarchy's floating presentation terminal (falling back to
// xdg-terminal-exec when outside a full Omarchy installation).
class OmarchyTerminalLauncher : public ITerminalLauncher {
public:
    bool launchInteractiveCommand(const QString &shellCommand, QString *errorOut = nullptr) override;
    bool isAvailable() const override;
};

} // namespace oma::infra
