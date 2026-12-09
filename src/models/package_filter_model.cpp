#include "models/package_filter_model.h"

#include "domain/installed_package.h"
#include "models/package_list_model.h"

#include <QDateTime>

namespace oma::models {

PackageFilterModel::PackageFilterModel(QObject *parent) : QSortFilterProxyModel(parent) {
    setDynamicSortFilter(true);
    sort(0, Qt::AscendingOrder);

    connect(this, &QAbstractItemModel::rowsInserted, this, &PackageFilterModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &PackageFilterModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &PackageFilterModel::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &PackageFilterModel::countChanged);
}

void PackageFilterModel::setSearchText(const QString &text) {
    if (searchText_ == text) {
        return;
    }
    beginFilterChange();
    searchText_ = text;
    endFilterChange();
    emit searchTextChanged();
    emit countChanged();
}

void PackageFilterModel::setScopeFilter(int scope) {
    if (scopeFilter_ == scope) {
        return;
    }
    beginFilterChange();
    scopeFilter_ = scope;
    endFilterChange();
    emit scopeFilterChanged();
    emit countChanged();
}

void PackageFilterModel::setSortBy(int sortMode) {
    if (sortBy_ == sortMode) {
        return;
    }
    sortBy_ = sortMode;
    invalidate();
    sort(0, Qt::AscendingOrder);
    emit sortByChanged();
}

QString PackageFilterModel::nameAt(int proxyRow) const {
    if (proxyRow < 0 || proxyRow >= rowCount()) {
        return {};
    }
    return data(index(proxyRow, 0), PackageListModel::NameRole).toString();
}

bool PackageFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const {
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);

    switch (scopeFilter_) {
    case ExplicitScope:
        if (static_cast<domain::InstallReason>(idx.data(PackageListModel::InstallReasonRole).toInt())
            != domain::InstallReason::Explicit) {
            return false;
        }
        break;
    case UpdatableScope:
        if (!idx.data(PackageListModel::HasUpdateRole).toBool()) {
            return false;
        }
        break;
    case AurScope:
        if (static_cast<domain::PackageRepoKind>(idx.data(PackageListModel::RepositoryRole).toInt())
            != domain::PackageRepoKind::Aur) {
            return false;
        }
        break;
    case OrphansScope:
        if (!idx.data(PackageListModel::IsOrphanRole).toBool()) {
            return false;
        }
        break;
    case AllScope:
    default:
        break;
    }

    const QString query = searchText_.trimmed();
    if (query.isEmpty()) {
        return true;
    }

    return idx.data(PackageListModel::NameRole).toString().contains(query, Qt::CaseInsensitive)
        || idx.data(PackageListModel::DescriptionRole).toString().contains(query, Qt::CaseInsensitive);
}

bool PackageFilterModel::lessThan(const QModelIndex &sourceLeft, const QModelIndex &sourceRight) const {
    if (sortBy_ == SortBySize) {
        const qint64 leftBytes = sourceLeft.data(PackageListModel::InstalledBytesRole).toLongLong();
        const qint64 rightBytes = sourceRight.data(PackageListModel::InstalledBytesRole).toLongLong();
        if (leftBytes != rightBytes) {
            return leftBytes > rightBytes; // Largest first
        }
    } else if (sortBy_ == SortByInstallDate) {
        const QDateTime leftDate = sourceLeft.data(PackageListModel::InstallDateRole).toDateTime();
        const QDateTime rightDate = sourceRight.data(PackageListModel::InstallDateRole).toDateTime();
        if (leftDate != rightDate) {
            return leftDate > rightDate; // Newest first
        }
    }
    const QString leftName = sourceLeft.data(PackageListModel::NameRole).toString();
    const QString rightName = sourceRight.data(PackageListModel::NameRole).toString();
    return leftName.compare(rightName, Qt::CaseInsensitive) < 0;
}

} // namespace oma::models
