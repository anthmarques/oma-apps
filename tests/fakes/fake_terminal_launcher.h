#pragma once

#include "infra/i_terminal_launcher.h"

#include <QStringList>

namespace oma::testing {

// Deterministic fake ITerminalLauncher recording launched commands.
class FakeTerminalLauncher : public infra::ITerminalLauncher {
public:
    void setAvailable(bool available) { available_ = available; }
    void setShouldSucceed(bool succeed) { shouldSucceed_ = succeed; }

    bool launchInteractiveCommand(const QString &shellCommand, QString *errorOut = nullptr) override {
        launchedCommands_.push_back(shellCommand);
        if (!shouldSucceed_) {
            if (errorOut) {
                *errorOut = QStringLiteral("Fake terminal launch failure");
            }
            return false;
        }
        return true;
    }

    bool isAvailable() const override { return available_; }

    const QStringList &launchedCommands() const { return launchedCommands_; }

private:
    bool available_ = true;
    bool shouldSucceed_ = true;
    QStringList launchedCommands_;
};

} // namespace oma::testing
