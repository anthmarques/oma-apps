#pragma once

#include "domain/installed_app.h"
#include "domain/removal_plan.h"
#include "infra/i_process_runner.h"

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace oma::services {

// Performs non-mutating dry-run safety analysis before uninstalling a package
// or Omarchy web application.
class RemovalAnalyzerService {
public:
    explicit RemovalAnalyzerService(infra::IProcessRunner &runner);

    domain::RemovalPlan analyzePackageRemoval(const QString &packageName,
                                              const QVector<domain::InstalledApp> &installedApps = {}) const;
    domain::RemovalPlan analyzeWebAppRemoval(const domain::InstalledApp &app) const;

    // Pure parsers exposed for deterministic unit testing.
    static QVector<QPair<QString, qint64>> parseDryRunPackages(const QString &stdoutText);
    static QStringList parseBlockingReverseDeps(const QString &stderrText);

private:
    infra::IProcessRunner &runner_;
};

} // namespace oma::services
