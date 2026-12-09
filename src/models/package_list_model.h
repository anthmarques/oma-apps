#pragma once

#include "domain/installed_package.h"

#include <QAbstractListModel>
#include <QVector>
#include <optional>

namespace oma::models {

class PackageListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        VersionRole,
        DescriptionRole,
        UrlRole,
        RepositoryRole,
        InstallReasonRole,
        IsOrphanRole,
        InstalledBytesRole,
        FormattedSizeRole,
        InstallDateRole,
        RequiredByRole,
        OptionalForRole,
        HasUpdateRole,
        AvailableVersionRole,
    };

    explicit PackageListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setPackages(QVector<domain::InstalledPackage> packages);
    const QVector<domain::InstalledPackage> &packages() const { return packages_; }
    std::optional<domain::InstalledPackage> findByName(const QString &name) const;

private:
    QVector<domain::InstalledPackage> packages_;
};

} // namespace oma::models
