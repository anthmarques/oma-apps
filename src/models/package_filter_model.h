#pragma once

#include <QSortFilterProxyModel>
#include <QString>

namespace oma::models {

class PackageFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(int scopeFilter READ scopeFilter WRITE setScopeFilter NOTIFY scopeFilterChanged)
    Q_PROPERTY(int sortBy READ sortBy WRITE setSortBy NOTIFY sortByChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum ScopeFilter {
        ExplicitScope = 0,
        UpdatableScope = 1,
        AurScope = 2,
        OrphansScope = 3,
        AllScope = 4,
    };
    Q_ENUM(ScopeFilter)

    enum SortBy {
        SortByName = 0,
        SortBySize = 1,
        SortByInstallDate = 2,
    };
    Q_ENUM(SortBy)

    explicit PackageFilterModel(QObject *parent = nullptr);

    QString searchText() const { return searchText_; }
    void setSearchText(const QString &text);

    int scopeFilter() const { return scopeFilter_; }
    void setScopeFilter(int scope);

    int sortBy() const { return sortBy_; }
    void setSortBy(int sort);

    int count() const { return rowCount(); }

    Q_INVOKABLE QString nameAt(int proxyRow) const;

signals:
    void searchTextChanged();
    void scopeFilterChanged();
    void sortByChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &sourceLeft, const QModelIndex &sourceRight) const override;

private:
    QString searchText_;
    int scopeFilter_ = ExplicitScope;
    int sortBy_ = SortByName;
};

} // namespace oma::models
