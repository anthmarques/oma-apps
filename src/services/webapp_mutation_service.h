#pragma once

#include "domain/installed_app.h"
#include "domain/operation_result.h"
#include "infra/i_process_runner.h"

#include <QString>

namespace oma::services {

// Removes Omarchy web applications cleanly without requiring root privileges.
class WebAppMutationService {
public:
    explicit WebAppMutationService(infra::IProcessRunner &runner, QString iconDir = {}, QString oldIconDir = {});

    domain::OperationResult removeWebApp(const domain::InstalledApp &app) const;

    static QString defaultIconDir();
    static QString defaultOldIconDir();
    static QString slugifyIconName(const QString &name);

private:
    infra::IProcessRunner &runner_;
    QString iconDir_;
    QString oldIconDir_;
};

} // namespace oma::services
