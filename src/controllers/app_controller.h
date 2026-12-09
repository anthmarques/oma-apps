#pragma once

#include "domain/installed_app.h"
#include "domain/installed_package.h"
#include "domain/operation_result.h"
#include "domain/removal_plan.h"
#include "domain/single_update_result.h"
#include "domain/update_candidate.h"
#include "infra/i_app_launcher.h"
#include "infra/i_filesystem_watcher.h"
#include "models/application_filter_model.h"
#include "models/application_list_model.h"
#include "models/package_filter_model.h"
#include "models/package_list_model.h"
#include "services/application_discovery_service.h"
#include "services/package_catalog_service.h"
#include "services/package_mutation_service.h"
#include "services/removal_analyzer_service.h"
#include "services/update_check_service.h"
#include "services/webapp_mutation_service.h"

#include <QEventLoopLocker>
#include <QObject>
#include <QVariantMap>
#include <memory>

namespace oma {

// Thin reactive presentation facade exposed to QML.
// Dispatches all slow service work off the GUI thread, keeps models and
// selection state in sync, and guards active mutations with QEventLoopLocker.
class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int activeTab READ activeTab WRITE setActiveTab NOTIFY activeTabChanged)
    Q_PROPERTY(oma::models::ApplicationFilterModel *applicationModel READ applicationModel CONSTANT)
    Q_PROPERTY(oma::models::PackageFilterModel *packageModel READ packageModel CONSTANT)
    Q_PROPERTY(QVariantMap selectedApp READ selectedApp NOTIFY selectedAppChanged)
    Q_PROPERTY(QVariantMap selectedPackage READ selectedPackage NOTIFY selectedPackageChanged)
    Q_PROPERTY(int totalAppCount READ totalAppCount NOTIFY countsChanged)
    Q_PROPERTY(int totalPackageCount READ totalPackageCount NOTIFY countsChanged)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY countsChanged)
    Q_PROPERTY(bool isLoading READ isLoading NOTIFY busyStateChanged)
    Q_PROPERTY(bool isCheckingUpdates READ isCheckingUpdates NOTIFY busyStateChanged)
    Q_PROPERTY(bool isCheckingSingleUpdate READ isCheckingSingleUpdate NOTIFY busyStateChanged)
    Q_PROPERTY(bool isAnalyzingRemoval READ isAnalyzingRemoval NOTIFY busyStateChanged)
    Q_PROPERTY(bool isMutating READ isMutating NOTIFY busyStateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY bannerChanged)
    Q_PROPERTY(QString warningMessage READ warningMessage NOTIFY bannerChanged)
    Q_PROPERTY(QString successMessage READ successMessage NOTIFY bannerChanged)
    Q_PROPERTY(QString singleUpdateStatus READ singleUpdateStatus NOTIFY singleUpdateChanged)
    Q_PROPERTY(QString singleUpdateTargetName READ singleUpdateTargetName NOTIFY singleUpdateChanged)
    Q_PROPERTY(QString singleUpdateTargetVersion READ singleUpdateTargetVersion NOTIFY singleUpdateChanged)
    Q_PROPERTY(QString singleUpdateMessage READ singleUpdateMessage NOTIFY singleUpdateChanged)
    Q_PROPERTY(bool removalDialogOpen READ removalDialogOpen NOTIFY removalDialogChanged)
    Q_PROPERTY(QVariantMap pendingRemovalPlan READ pendingRemovalPlan NOTIFY removalDialogChanged)
    Q_PROPERTY(bool operationDialogOpen READ operationDialogOpen NOTIFY operationDialogChanged)
    Q_PROPERTY(QString operationKind READ operationKind NOTIFY operationDialogChanged)
    Q_PROPERTY(QString operationTarget READ operationTarget NOTIFY operationDialogChanged)
    Q_PROPERTY(QString operationDisplayName READ operationDisplayName NOTIFY operationDialogChanged)
    Q_PROPERTY(int operationRemovedCount READ operationRemovedCount NOTIFY operationDialogChanged)
    Q_PROPERTY(QString operationReclaimedSize READ operationReclaimedSize NOTIFY operationDialogChanged)
    Q_PROPERTY(QString operationLog READ operationLog NOTIFY operationLogChanged)
    Q_PROPERTY(QString operationStatus READ operationStatus NOTIFY operationDialogChanged)
    Q_PROPERTY(QString operationError READ operationError NOTIFY operationDialogChanged)
    Q_PROPERTY(bool requiresTerminalFallback READ requiresTerminalFallback NOTIFY operationDialogChanged)

public:
    enum Tab {
        ApplicationsTab = 0,
        PackagesTab = 1,
    };
    Q_ENUM(Tab)

    struct Services {
        services::PackageCatalogService *packageCatalog = nullptr;
        services::ApplicationDiscoveryService *appDiscovery = nullptr;
        services::UpdateCheckService *updateCheck = nullptr;
        services::RemovalAnalyzerService *removalAnalyzer = nullptr;
        services::PackageMutationService *packageMutation = nullptr;
        services::WebAppMutationService *webAppMutation = nullptr;
        infra::IFilesystemWatcher *watcher = nullptr;
        infra::IAppLauncher *appLauncher = nullptr;
    };

    explicit AppController(QObject *parent = nullptr);
    explicit AppController(Services services, QObject *parent = nullptr);
    ~AppController() override;

    int activeTab() const { return activeTab_; }
    Q_INVOKABLE void setActiveTab(int tab);

    models::ApplicationFilterModel *applicationModel() { return &appFilterModel_; }
    models::PackageFilterModel *packageModel() { return &pkgFilterModel_; }

    QVariantMap selectedApp() const { return selectedApp_; }
    QVariantMap selectedPackage() const { return selectedPackage_; }

    int totalAppCount() const { return appListModel_.rowCount(); }
    int totalPackageCount() const { return pkgListModel_.rowCount(); }
    int updateCount() const { return static_cast<int>(cachedUpdates_.size()); }

    bool isLoading() const { return isLoading_; }
    bool isCheckingUpdates() const { return isCheckingUpdates_; }
    bool isCheckingSingleUpdate() const { return isCheckingSingleUpdate_; }
    bool isAnalyzingRemoval() const { return isAnalyzingRemoval_; }
    bool isMutating() const { return isMutating_; }

    QString errorMessage() const { return errorMessage_; }
    QString warningMessage() const { return warningMessage_; }
    QString successMessage() const { return successMessage_; }

    QString singleUpdateStatus() const { return singleUpdateStatus_; }
    QString singleUpdateTargetName() const { return singleUpdateTargetName_; }
    QString singleUpdateTargetVersion() const { return singleUpdateTargetVersion_; }
    QString singleUpdateMessage() const { return singleUpdateMessage_; }

    bool removalDialogOpen() const { return removalDialogOpen_; }
    QVariantMap pendingRemovalPlan() const { return pendingRemovalPlan_; }

    bool operationDialogOpen() const { return operationDialogOpen_; }
    QString operationKind() const { return operationKind_; }
    QString operationTarget() const { return operationTarget_; }
    QString operationDisplayName() const { return operationDisplayName_; }
    int operationRemovedCount() const { return operationRemovedCount_; }
    QString operationReclaimedSize() const { return operationReclaimedSize_; }
    QString operationLog() const { return operationLog_; }
    QString operationStatus() const { return operationStatus_; }
    QString operationError() const { return operationError_; }
    bool requiresTerminalFallback() const { return requiresTerminalFallback_; }

    // Synchronous snapshot loaders for deterministic UI testing.
    void loadSnapshot(QVector<domain::InstalledApp> apps, QVector<domain::InstalledPackage> packages,
                      QVector<domain::UpdateCandidate> updates = {});
    void showRemovalPlanForTest(const domain::RemovalPlan &plan);
    void showOperationForTest(const QString &kind, const QString &target, const QString &status,
                              const QString &log, const QString &error = {}, bool terminalFallback = false,
                              const QString &displayName = {}, int removedCount = 0,
                              const QString &reclaimedSize = {});

    Q_INVOKABLE void selectApplicationById(const QString &appId);
    Q_INVOKABLE void selectPackageByName(const QString &pkgName);
    Q_INVOKABLE void openSelectedApp();
    Q_INVOKABLE void refreshCatalog();
    Q_INVOKABLE void checkUpdates();
    Q_INVOKABLE void checkSelectedUpdate();
    Q_INVOKABLE void updateSelectedAurPackage();
    Q_INVOKABLE void requestUninstallSelected();
    Q_INVOKABLE void cancelRemovalDialog();
    Q_INVOKABLE void confirmRemoval();
    Q_INVOKABLE void startSystemUpdate();
    Q_INVOKABLE void openTerminalFallback();
    Q_INVOKABLE void closeOperationDialog();
    Q_INVOKABLE void dismissBanner();

signals:
    void activeTabChanged();
    void selectedAppChanged();
    void selectedPackageChanged();
    void countsChanged();
    void busyStateChanged();
    void bannerChanged();
    void singleUpdateChanged();
    void removalDialogChanged();
    void operationDialogChanged();
    void operationLogChanged();

private:
    void clearSingleUpdateStatus();
    void applyUpdatesToModels();
    void refreshSelectionMaps();
    void finishMutation(const domain::OperationResult &result, bool refreshOnSuccess);

    static QVariantMap appToMap(const domain::InstalledApp &app);
    static QVariantMap packageToMap(const domain::InstalledPackage &pkg);
    static QVariantMap planToMap(const domain::RemovalPlan &plan);

    Services services_;
    int activeTab_ = ApplicationsTab;

    models::ApplicationListModel appListModel_;
    models::ApplicationFilterModel appFilterModel_;
    models::PackageListModel pkgListModel_;
    models::PackageFilterModel pkgFilterModel_;

    QVector<domain::UpdateCandidate> cachedUpdates_;
    QString selectedAppId_;
    QString selectedPackageName_;
    QVariantMap selectedApp_;
    QVariantMap selectedPackage_;

    bool isLoading_ = false;
    bool isCheckingUpdates_ = false;
    bool isCheckingSingleUpdate_ = false;
    bool isAnalyzingRemoval_ = false;
    bool isMutating_ = false;

    QString errorMessage_;
    QString warningMessage_;
    QString successMessage_;

    QString singleUpdateStatus_;
    QString singleUpdateTargetName_;
    QString singleUpdateTargetVersion_;
    QString singleUpdateMessage_;

    bool removalDialogOpen_ = false;
    domain::RemovalPlan pendingPlan_;
    std::optional<domain::InstalledApp> pendingWebApp_;
    QVariantMap pendingRemovalPlan_;

    bool operationDialogOpen_ = false;
    QString operationKind_;
    QString operationTarget_;
    QString operationDisplayName_;
    int operationRemovedCount_ = 0;
    QString operationReclaimedSize_;
    QString operationLog_;
    QString operationStatus_;
    QString operationError_;
    bool requiresTerminalFallback_ = false;

    std::unique_ptr<QEventLoopLocker> mutationLocker_;
};

} // namespace oma
