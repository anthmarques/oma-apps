#pragma once

#include <QSortFilterProxyModel>
#include <QString>

namespace oma::models {

class ApplicationFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(int sourceFilter READ sourceFilter WRITE setSourceFilter NOTIFY sourceFilterChanged)
    Q_PROPERTY(int sortBy READ sortBy WRITE setSortBy NOTIFY sortByChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum SourceFilter {
        AllSources = 0,
        NativeSources = 1,
        AurSources = 2,
        WebAppSources = 3,
    };
    Q_ENUM(SourceFilter)

    enum SortBy {
        SortByName = 0,
        SortBySize = 1,
    };
    Q_ENUM(SortBy)

    explicit ApplicationFilterModel(QObject *parent = nullptr);

    QString searchText() const { return searchText_; }
    void setSearchText(const QString &text);

    int sourceFilter() const { return sourceFilter_; }
    void setSourceFilter(int filter);

    int sortBy() const { return sortBy_; }
    void setSortBy(int sort);

    int count() const { return rowCount(); }

    Q_INVOKABLE QString idAt(int proxyRow) const;

signals:
    void searchTextChanged();
    void sourceFilterChanged();
    void sortByChanged();
    void countChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &sourceLeft, const QModelIndex &sourceRight) const override;

private:
    QString searchText_;
    int sourceFilter_ = AllSources;
    int sortBy_ = SortByName;
};

} // namespace oma::models
