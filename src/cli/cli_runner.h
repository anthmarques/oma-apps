#pragma once

#include "cli/cli_parser.h"
#include "services/application_discovery_service.h"
#include "services/package_catalog_service.h"
#include "services/removal_analyzer_service.h"
#include "services/update_check_service.h"

#include <QString>

namespace oma::cli {

struct CliOutput {
    int exitCode = 0;
    QString stdoutText = {};
    QString stderrText = {};
};

// Executes headless CLI subcommands against the shared services layer and
// produces either human-readable text or stable JSON output.
class CliRunner {
public:
    CliRunner(services::PackageCatalogService &packageCatalog,
              services::ApplicationDiscoveryService &appDiscovery,
              services::UpdateCheckService &updateCheck,
              services::RemovalAnalyzerService &removalAnalyzer);

    CliOutput execute(const CliOptions &options, const QString &version) const;

private:
    CliOutput runListApps(bool json) const;
    CliOutput runListPackages(PackageListFilter filter, bool json) const;
    CliOutput runUpdates(bool json) const;
    CliOutput runCheck(const QString &target, bool json) const;
    CliOutput runInspect(const QString &target, bool json) const;

    services::PackageCatalogService &packageCatalog_;
    services::ApplicationDiscoveryService &appDiscovery_;
    services::UpdateCheckService &updateCheck_;
    services::RemovalAnalyzerService &removalAnalyzer_;
};

} // namespace oma::cli
