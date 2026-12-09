#include "models/application_list_model.h"

#include "models/format_utils.h"

namespace oma::models {

ApplicationListModel::ApplicationListModel(QObject *parent) : QAbstractListModel(parent) {}

int ApplicationListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : static_cast<int>(apps_.size());
}

QVariant ApplicationListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= apps_.size()) {
        return {};
    }
    const domain::InstalledApp &app = apps_[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return app.name;
    case IdRole:
        return app.id;
    case GenericNameRole:
        return app.genericName;
    case CommentRole:
        return app.comment;
    case IconNameRole:
        return app.iconName;
    case DesktopFilePathRole:
        return app.desktopFilePath;
    case ExecCommandRole:
        return app.execCommand;
    case CategoriesRole:
        return app.categories;
    case SourceKindRole:
        return static_cast<int>(app.sourceKind);
    case OwningPackageRole:
        return app.owningPackage;
    case VersionRole:
        return app.version;
    case InstalledBytesRole:
        return app.installedBytes;
    case FormattedSizeRole:
        return app.installedBytes > 0 ? formatByteSize(app.installedBytes) : QString();
    case InstallDateRole:
        return app.installDate;
    case HasUpdateRole:
        return app.hasUpdate();
    case AvailableVersionRole:
        return app.availableVersion;
    case CanUninstallRole:
        return app.sourceKind == domain::AppSourceKind::OmarchyWebApp || !app.owningPackage.isEmpty();
    }
    return {};
}

QHash<int, QByteArray> ApplicationListModel::roleNames() const {
    return {
        {IdRole, "appId"},
        {NameRole, "name"},
        {GenericNameRole, "genericName"},
        {CommentRole, "comment"},
        {IconNameRole, "iconName"},
        {DesktopFilePathRole, "desktopFilePath"},
        {ExecCommandRole, "execCommand"},
        {CategoriesRole, "categories"},
        {SourceKindRole, "sourceKind"},
        {OwningPackageRole, "owningPackage"},
        {VersionRole, "version"},
        {InstalledBytesRole, "installedBytes"},
        {FormattedSizeRole, "formattedSize"},
        {InstallDateRole, "installDate"},
        {HasUpdateRole, "hasUpdate"},
        {AvailableVersionRole, "availableVersion"},
        {CanUninstallRole, "canUninstall"},
    };
}

void ApplicationListModel::setApplications(QVector<domain::InstalledApp> apps) {
    beginResetModel();
    apps_ = std::move(apps);
    endResetModel();
}

std::optional<domain::InstalledApp> ApplicationListModel::findById(const QString &id) const {
    for (const auto &app : apps_) {
        if (app.id == id) {
            return app;
        }
    }
    return std::nullopt;
}

} // namespace oma::models
