#pragma once

#include <QString>

namespace oma::infra {

// Abstract boundary for launching desktop applications from their .desktop files.
class IAppLauncher {
public:
    virtual ~IAppLauncher() = default;

    virtual bool launchDesktopFile(const QString &desktopFilePath, QString *errorOut = nullptr) = 0;
    virtual bool isAvailable() const = 0;
};

} // namespace oma::infra
