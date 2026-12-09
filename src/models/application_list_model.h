#pragma once

#include "domain/installed_app.h"

#include <QAbstractListModel>
#include <QVector>
#include <optional>

namespace oma::models {

class ApplicationListModel : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        GenericNameRole,
        CommentRole,
        IconNameRole,
        DesktopFilePathRole,
        ExecCommandRole,
        CategoriesRole,
        SourceKindRole,
        OwningPackageRole,
        VersionRole,
        InstalledBytesRole,
        FormattedSizeRole,
        InstallDateRole,
        HasUpdateRole,
        AvailableVersionRole,
        CanUninstallRole,
    };

    explicit ApplicationListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setApplications(QVector<domain::InstalledApp> apps);
    const QVector<domain::InstalledApp> &applications() const { return apps_; }
    std::optional<domain::InstalledApp> findById(const QString &id) const;

private:
    QVector<domain::InstalledApp> apps_;
};

} // namespace oma::models
