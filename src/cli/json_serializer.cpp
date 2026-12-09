#include "cli/json_serializer.h"

#include <QJsonDocument>

namespace oma::cli {

namespace {

QJsonArray toJsonStringArray(const QStringList &list) {
    QJsonArray arr;
    for (const QString &item : list) {
        arr.append(item);
    }
    return arr;
}

} // namespace

QString JsonSerializer::toString(domain::AppSourceKind kind) {
    switch (kind) {
    case domain::AppSourceKind::NativePackage:
        return QStringLiteral("native_package");
    case domain::AppSourceKind::AurPackage:
        return QStringLiteral("aur_package");
    case domain::AppSourceKind::OmarchyWebApp:
        return QStringLiteral("omarchy_webapp");
    case domain::AppSourceKind::LocalDesktop:
        return QStringLiteral("local_desktop");
    }
    return QStringLiteral("local_desktop");
}

QString JsonSerializer::toString(domain::PackageRepoKind kind) {
    switch (kind) {
    case domain::PackageRepoKind::Official:
        return QStringLiteral("official");
    case domain::PackageRepoKind::Aur:
        return QStringLiteral("aur");
    case domain::PackageRepoKind::Local:
        return QStringLiteral("local");
    }
    return QStringLiteral("official");
}

QString JsonSerializer::toString(domain::InstallReason reason) {
    switch (reason) {
    case domain::InstallReason::Explicit:
        return QStringLiteral("explicit");
    case domain::InstallReason::Dependency:
        return QStringLiteral("dependency");
    }
    return QStringLiteral("explicit");
}

QString JsonSerializer::toString(domain::UpdateSource source) {
    switch (source) {
    case domain::UpdateSource::Official:
        return QStringLiteral("official");
    case domain::UpdateSource::Aur:
        return QStringLiteral("aur");
    }
    return QStringLiteral("official");
}

QString JsonSerializer::toString(domain::SingleUpdateStatus status) {
    switch (status) {
    case domain::SingleUpdateStatus::UpToDate:
        return QStringLiteral("up_to_date");
    case domain::SingleUpdateStatus::UpdateAvailable:
        return QStringLiteral("update_available");
    case domain::SingleUpdateStatus::NotInRepository:
        return QStringLiteral("not_in_repository");
    case domain::SingleUpdateStatus::NotManaged:
        return QStringLiteral("not_managed");
    case domain::SingleUpdateStatus::CheckFailed:
        return QStringLiteral("check_failed");
    }
    return QStringLiteral("check_failed");
}

QString JsonSerializer::toString(domain::RemovalTargetKind kind) {
    switch (kind) {
    case domain::RemovalTargetKind::Package:
        return QStringLiteral("package");
    case domain::RemovalTargetKind::WebApp:
        return QStringLiteral("webapp");
    }
    return QStringLiteral("package");
}

QString JsonSerializer::toString(PackageListFilter filter) {
    switch (filter) {
    case PackageListFilter::Explicit:
        return QStringLiteral("explicit");
    case PackageListFilter::All:
        return QStringLiteral("all");
    case PackageListFilter::Aur:
        return QStringLiteral("aur");
    case PackageListFilter::Orphans:
        return QStringLiteral("orphans");
    }
    return QStringLiteral("explicit");
}

QJsonObject JsonSerializer::toJson(const domain::InstalledApp &app) {
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), app.id);
    obj.insert(QStringLiteral("name"), app.name);
    obj.insert(QStringLiteral("generic_name"), app.genericName);
    obj.insert(QStringLiteral("comment"), app.comment);
    obj.insert(QStringLiteral("icon_name"), app.iconName);
    obj.insert(QStringLiteral("desktop_file_path"), app.desktopFilePath);
    obj.insert(QStringLiteral("exec"), app.execCommand);
    obj.insert(QStringLiteral("categories"), toJsonStringArray(app.categories));
    obj.insert(QStringLiteral("source"), toString(app.sourceKind));
    obj.insert(QStringLiteral("owning_package"), app.owningPackage);
    obj.insert(QStringLiteral("version"), app.version);
    obj.insert(QStringLiteral("installed_bytes"), app.installedBytes);
    obj.insert(QStringLiteral("install_date"),
               app.installDate.isValid() ? app.installDate.toString(Qt::ISODate) : QString());
    obj.insert(QStringLiteral("available_version"), app.availableVersion);
    return obj;
}

QJsonArray JsonSerializer::toJsonArray(const QVector<domain::InstalledApp> &apps) {
    QJsonArray arr;
    for (const auto &app : apps) {
        arr.append(toJson(app));
    }
    return arr;
}

QJsonObject JsonSerializer::toJson(const domain::InstalledPackage &pkg) {
    QJsonObject obj;
    obj.insert(QStringLiteral("name"), pkg.name);
    obj.insert(QStringLiteral("version"), pkg.version);
    obj.insert(QStringLiteral("description"), pkg.description);
    obj.insert(QStringLiteral("url"), pkg.url);
    obj.insert(QStringLiteral("repository"), toString(pkg.repository));
    obj.insert(QStringLiteral("install_reason"), toString(pkg.installReason));
    obj.insert(QStringLiteral("is_orphan"), pkg.isOrphan);
    obj.insert(QStringLiteral("installed_bytes"), pkg.installedBytes);
    obj.insert(QStringLiteral("install_date"),
               pkg.installDate.isValid() ? pkg.installDate.toString(Qt::ISODate) : QString());
    obj.insert(QStringLiteral("required_by"), toJsonStringArray(pkg.requiredBy));
    obj.insert(QStringLiteral("optional_for"), toJsonStringArray(pkg.optionalFor));
    obj.insert(QStringLiteral("available_version"), pkg.availableVersion);
    return obj;
}

QJsonArray JsonSerializer::toJsonArray(const QVector<domain::InstalledPackage> &packages) {
    QJsonArray arr;
    for (const auto &pkg : packages) {
        arr.append(toJson(pkg));
    }
    return arr;
}

QJsonObject JsonSerializer::toJson(const domain::UpdateCandidate &candidate) {
    QJsonObject obj;
    obj.insert(QStringLiteral("package"), candidate.packageName);
    obj.insert(QStringLiteral("current_version"), candidate.currentVersion);
    obj.insert(QStringLiteral("target_version"), candidate.targetVersion);
    obj.insert(QStringLiteral("source"), toString(candidate.source));
    return obj;
}

QJsonArray JsonSerializer::toJsonArray(const QVector<domain::UpdateCandidate> &updates) {
    QJsonArray arr;
    for (const auto &item : updates) {
        arr.append(toJson(item));
    }
    return arr;
}

QJsonObject JsonSerializer::toJson(const domain::SingleUpdateResult &result) {
    QJsonObject obj;
    obj.insert(QStringLiteral("package"), result.packageName);
    obj.insert(QStringLiteral("status"), toString(result.status));
    obj.insert(QStringLiteral("current_version"), result.currentVersion);
    obj.insert(QStringLiteral("target_version"), result.targetVersion);
    obj.insert(QStringLiteral("source"), toString(result.source));
    obj.insert(QStringLiteral("message"), result.message);
    return obj;
}

QJsonObject JsonSerializer::toJson(const domain::RemovalPlan &plan) {
    QJsonObject obj;
    obj.insert(QStringLiteral("target"), plan.targetName);
    obj.insert(QStringLiteral("target_kind"), toString(plan.targetKind));
    obj.insert(QStringLiteral("packages_to_remove"), toJsonStringArray(plan.packagesToRemove));
    obj.insert(QStringLiteral("affected_apps"), toJsonStringArray(plan.affectedApps));
    obj.insert(QStringLiteral("reverse_dependencies"), toJsonStringArray(plan.reverseDependencies));
    obj.insert(QStringLiteral("reclaimed_bytes"), plan.reclaimedBytes);
    obj.insert(QStringLiteral("warnings"), toJsonStringArray(plan.warnings));
    obj.insert(QStringLiteral("blocked"), plan.blocked);
    obj.insert(QStringLiteral("block_reason"), plan.blockReason);
    return obj;
}

QString JsonSerializer::formatDocument(const QJsonObject &root) {
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

} // namespace oma::cli
