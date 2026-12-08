#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

namespace oma::domain {

enum class AppSourceKind {
    NativePackage,
    AurPackage,
    OmarchyWebApp,
    LocalDesktop,
};

struct InstalledApp {
    QString id = {};
    QString name = {};
    QString genericName = {};
    QString comment = {};
    QString iconName = {};
    QString desktopFilePath = {};
    QString execCommand = {};
    QStringList categories = {};
    AppSourceKind sourceKind = AppSourceKind::LocalDesktop;
    QString owningPackage = {};
    QString version = {};
    qint64 installedBytes = 0;
    QDateTime installDate = {};
    QString availableVersion = {};

    bool hasUpdate() const { return !availableVersion.isEmpty(); }
    bool operator==(const InstalledApp &) const = default;
};

} // namespace oma::domain
