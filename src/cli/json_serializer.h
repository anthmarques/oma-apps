#pragma once

#include "cli/cli_parser.h"
#include "domain/installed_app.h"
#include "domain/installed_package.h"
#include "domain/removal_plan.h"
#include "domain/single_update_result.h"
#include "domain/update_candidate.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace oma::cli {

// Pure serializers converting domain value objects to stable JSON schemas.
class JsonSerializer {
public:
    static QString toString(domain::AppSourceKind kind);
    static QString toString(domain::PackageRepoKind kind);
    static QString toString(domain::InstallReason reason);
    static QString toString(domain::UpdateSource source);
    static QString toString(domain::SingleUpdateStatus status);
    static QString toString(domain::RemovalTargetKind kind);
    static QString toString(PackageListFilter filter);

    static QJsonObject toJson(const domain::InstalledApp &app);
    static QJsonArray toJsonArray(const QVector<domain::InstalledApp> &apps);

    static QJsonObject toJson(const domain::InstalledPackage &pkg);
    static QJsonArray toJsonArray(const QVector<domain::InstalledPackage> &packages);

    static QJsonObject toJson(const domain::UpdateCandidate &candidate);
    static QJsonArray toJsonArray(const QVector<domain::UpdateCandidate> &updates);

    static QJsonObject toJson(const domain::SingleUpdateResult &result);

    static QJsonObject toJson(const domain::RemovalPlan &plan);

    static QString formatDocument(const QJsonObject &root);
};

} // namespace oma::cli
