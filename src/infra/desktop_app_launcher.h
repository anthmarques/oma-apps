#pragma once

#include "infra/i_app_launcher.h"

namespace oma::infra {

// Launches .desktop entries detached via `uwsm-app -- gio launch <path>` on
// Omarchy (falling back to `gio launch <path>`).
class DesktopAppLauncher : public IAppLauncher {
public:
    bool launchDesktopFile(const QString &desktopFilePath, QString *errorOut = nullptr) override;
    bool isAvailable() const override;
};

} // namespace oma::infra
