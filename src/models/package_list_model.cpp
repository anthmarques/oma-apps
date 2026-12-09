#include "models/package_list_model.h"

#include "models/format_utils.h"

namespace oma::models {

PackageListModel::PackageListModel(QObject *parent) : QAbstractListModel(parent) {}

int PackageListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(packages_.size());
}

QVariant PackageListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= packages_.size()) {
        return {};
    }
    const domain::InstalledPackage &pkg = packages_[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return pkg.name;
    case VersionRole:
        return pkg.version;
    case DescriptionRole:
        return pkg.description;
    case UrlRole:
        return pkg.url;
    case RepositoryRole:
        return static_cast<int>(pkg.repository);
    case InstallReasonRole:
        return static_cast<int>(pkg.installReason);
    case IsOrphanRole:
        return pkg.isOrphan;
    case InstalledBytesRole:
        return pkg.installedBytes;
    case FormattedSizeRole:
        return formatByteSize(pkg.installedBytes);
    case InstallDateRole:
        return pkg.installDate;
    case RequiredByRole:
        return pkg.requiredBy;
    case OptionalForRole:
        return pkg.optionalFor;
    case HasUpdateRole:
        return pkg.hasUpdate();
    case AvailableVersionRole:
        return pkg.availableVersion;
    }
    return {};
}

QHash<int, QByteArray> PackageListModel::roleNames() const {
    return {
        {NameRole, "name"},
        {VersionRole, "version"},
        {DescriptionRole, "description"},
        {UrlRole, "url"},
        {RepositoryRole, "repository"},
        {InstallReasonRole, "installReason"},
        {IsOrphanRole, "isOrphan"},
        {InstalledBytesRole, "installedBytes"},
        {FormattedSizeRole, "formattedSize"},
        {InstallDateRole, "installDate"},
        {RequiredByRole, "requiredBy"},
        {OptionalForRole, "optionalFor"},
        {HasUpdateRole, "hasUpdate"},
        {AvailableVersionRole, "availableVersion"},
    };
}

void PackageListModel::setPackages(QVector<domain::InstalledPackage> packages) {
    beginResetModel();
    packages_ = std::move(packages);
    endResetModel();
}

std::optional<domain::InstalledPackage> PackageListModel::findByName(const QString &name) const {
    for (const auto &pkg : packages_) {
        if (pkg.name == name) {
            return pkg;
        }
    }
    return std::nullopt;
}

} // namespace oma::models
