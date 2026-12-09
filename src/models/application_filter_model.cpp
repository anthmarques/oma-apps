#include "models/application_filter_model.h"

#include "domain/installed_app.h"
#include "models/application_list_model.h"

namespace oma::models {

ApplicationFilterModel::ApplicationFilterModel(QObject *parent) : QSortFilterProxyModel(parent) {
    setDynamicSortFilter(true);
    sort(0, Qt::AscendingOrder);

    connect(this, &QAbstractItemModel::rowsInserted, this, &ApplicationFilterModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &ApplicationFilterModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &ApplicationFilterModel::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &ApplicationFilterModel::countChanged);
}

void ApplicationFilterModel::setSearchText(const QString &text) {
    if (searchText_ == text) {
        return;
    }
    beginFilterChange();
    searchText_ = text;
    endFilterChange();
    emit searchTextChanged();
    emit countChanged();
}

void ApplicationFilterModel::setSourceFilter(int filter) {
    if (sourceFilter_ == filter) {
        return;
    }
    beginFilterChange();
    sourceFilter_ = filter;
    endFilterChange();
    emit sourceFilterChanged();
    emit countChanged();
}

void ApplicationFilterModel::setSortBy(int sortMode) {
    if (sortBy_ == sortMode) {
        return;
    }
    sortBy_ = sortMode;
    invalidate();
    sort(0, Qt::AscendingOrder);
    emit sortByChanged();
}

QString ApplicationFilterModel::idAt(int proxyRow) const {
    if (proxyRow < 0 || proxyRow >= rowCount()) {
        return {};
    }
    return data(index(proxyRow, 0), ApplicationListModel::IdRole).toString();
}

bool ApplicationFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const {
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    const auto sourceKind = static_cast<domain::AppSourceKind>(idx.data(ApplicationListModel::SourceKindRole).toInt());

    switch (sourceFilter_) {
    case NativeSources:
        if (sourceKind != domain::AppSourceKind::NativePackage) {
            return false;
        }
        break;
    case AurSources:
        if (sourceKind != domain::AppSourceKind::AurPackage) {
            return false;
        }
        break;
    case WebAppSources:
        if (sourceKind != domain::AppSourceKind::OmarchyWebApp) {
            return false;
        }
        break;
    case AllSources:
    default:
        break;
    }

    const QString query = searchText_.trimmed();
    if (query.isEmpty()) {
        return true;
    }

    const auto containsQuery = [&](int role) {
        return idx.data(role).toString().contains(query, Qt::CaseInsensitive);
    };

    if (containsQuery(ApplicationListModel::NameRole) || containsQuery(ApplicationListModel::CommentRole)
        || containsQuery(ApplicationListModel::GenericNameRole)
        || containsQuery(ApplicationListModel::OwningPackageRole)) {
        return true;
    }
    const QStringList categories = idx.data(ApplicationListModel::CategoriesRole).toStringList();
    for (const QString &cat : categories) {
        if (cat.contains(query, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

bool ApplicationFilterModel::lessThan(const QModelIndex &sourceLeft, const QModelIndex &sourceRight) const {
    if (sortBy_ == SortBySize) {
        const qint64 leftBytes = sourceLeft.data(ApplicationListModel::InstalledBytesRole).toLongLong();
        const qint64 rightBytes = sourceRight.data(ApplicationListModel::InstalledBytesRole).toLongLong();
        if (leftBytes != rightBytes) {
            return leftBytes > rightBytes; // Largest first
        }
    }
    const QString leftName = sourceLeft.data(ApplicationListModel::NameRole).toString();
    const QString rightName = sourceRight.data(ApplicationListModel::NameRole).toString();
    return leftName.compare(rightName, Qt::CaseInsensitive) < 0;
}

} // namespace oma::models
