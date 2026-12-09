#pragma once

#include "infra/i_app_launcher.h"

#include <QStringList>

namespace oma::testing {

// Deterministic fake IAppLauncher recording launched .desktop file paths.
class FakeAppLauncher : public infra::IAppLauncher {
public:
    void setAvailable(bool available) { available_ = available; }
    void setShouldSucceed(bool succeed) { shouldSucceed_ = succeed; }

    bool launchDesktopFile(const QString &desktopFilePath, QString *errorOut = nullptr) override {
        launchedDesktopFiles_.push_back(desktopFilePath);
        if (!shouldSucceed_) {
            if (errorOut) {
                *errorOut = QStringLiteral("Fake launch error");
            }
            return false;
        }
        return true;
    }

    bool isAvailable() const override { return available_; }

    const QStringList &launchedDesktopFiles() const { return launchedDesktopFiles_; }

private:
    bool available_ = true;
    bool shouldSucceed_ = true;
    QStringList launchedDesktopFiles_;
};

} // namespace oma::testing
