#include "controllers/app_controller.h"

#include "models/format_utils.h"

#include <QHash>
#include <QMetaObject>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

namespace oma {

namespace {

QString singleStatusKey(domain::SingleUpdateStatus status) {
    switch (status) {
    case domain::SingleUpdateStatus::UpToDate:
        return QStringLiteral("up_to_date");
    case domain::SingleUpdateStatus::UpdateAvailable:
        return QStringLiteral("update_available");
    case domain::SingleUpdateStatus::NotInRepository:
        return QStringLiteral("not_in_repository");
    case domain::SingleUpdateStatus::NotManaged:
        return QStringLiteral("not_managed");
    case domain::SingleUpdateStatus::CheckFailed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("failed");
}

} // namespace

AppController::AppController(QObject *parent) : AppController(Services{}, parent) {}

AppController::AppController(Services services, QObject *parent) : QObject(parent), services_(services) {
    appFilterModel_.setSourceModel(&appListModel_);
    pkgFilterModel_.setSourceModel(&pkgListModel_);

    if (services_.watcher) {
        connect(services_.watcher, &infra::IFilesystemWatcher::packagesChanged, this, [this]() {
            if (!isMutating_) {
                refreshCatalog();
            }
        });
        connect(services_.watcher, &infra::IFilesystemWatcher::applicationsChanged, this, [this]() {
            if (!isMutating_) {
                refreshCatalog();
            }
        });
        services_.watcher->start();
    }
}

AppController::~AppController() = default;

void AppController::setActiveTab(int tab) {
    if (tab != ApplicationsTab && tab != PackagesTab) {
        return;
    }
    if (activeTab_ == tab) {
        return;
    }
    activeTab_ = tab;
    clearSingleUpdateStatus();
    emit activeTabChanged();
}

void AppController::loadSnapshot(QVector<domain::InstalledApp> apps, QVector<domain::InstalledPackage> packages,
                                 QVector<domain::UpdateCandidate> updates) {
    cachedUpdates_ = std::move(updates);
    appListModel_.setApplications(std::move(apps));
    pkgListModel_.setPackages(std::move(packages));
    applyUpdatesToModels();
    refreshSelectionMaps();
    emit countsChanged();
}

void AppController::showRemovalPlanForTest(const domain::RemovalPlan &plan) {
    pendingPlan_ = plan;
    pendingRemovalPlan_ = planToMap(plan);
    removalDialogOpen_ = true;
    emit removalDialogChanged();
}

void AppController::showOperationForTest(const QString &kind, const QString &target, const QString &status,
                                         const QString &log, const QString &error, bool terminalFallback,
                                         const QString &displayName, int removedCount, const QString &reclaimedSize) {
    operationKind_ = kind;
    operationTarget_ = target;
    operationDisplayName_ = displayName.isEmpty() ? target : displayName;
    operationRemovedCount_ = removedCount;
    operationReclaimedSize_ = reclaimedSize;
    operationStatus_ = status;
    operationLog_ = log;
    operationError_ = error;
    requiresTerminalFallback_ = terminalFallback;
    operationDialogOpen_ = true;
    emit operationDialogChanged();
    emit operationLogChanged();
}

void AppController::clearSingleUpdateStatus() {
    if (singleUpdateStatus_.isEmpty() && singleUpdateMessage_.isEmpty()) {
        return;
    }
    singleUpdateStatus_.clear();
    singleUpdateTargetName_.clear();
    singleUpdateTargetVersion_.clear();
    singleUpdateMessage_.clear();
    emit singleUpdateChanged();
}

void AppController::selectApplicationById(const QString &appId) {
    if (selectedAppId_ == appId && !selectedApp_.isEmpty()) {
        return;
    }
    selectedAppId_ = appId;
    clearSingleUpdateStatus();
    if (const auto app = appListModel_.findById(appId)) {
        selectedApp_ = appToMap(*app);
    } else {
        selectedApp_.clear();
    }
    emit selectedAppChanged();
}

void AppController::selectPackageByName(const QString &pkgName) {
    if (selectedPackageName_ == pkgName && !selectedPackage_.isEmpty()) {
        return;
    }
    selectedPackageName_ = pkgName;
    clearSingleUpdateStatus();
    if (const auto pkg = pkgListModel_.findByName(pkgName)) {
        selectedPackage_ = packageToMap(*pkg);
    } else {
        selectedPackage_.clear();
    }
    emit selectedPackageChanged();
}

void AppController::openSelectedApp() {
    if (activeTab_ != ApplicationsTab || !services_.appLauncher) {
        return;
    }
    const auto app = appListModel_.findById(selectedAppId_);
    if (!app.has_value() || app->desktopFilePath.isEmpty()) {
        return;
    }

    QString err;
    if (!services_.appLauncher->launchDesktopFile(app->desktopFilePath, &err)) {
        errorMessage_ = err.isEmpty() ? QStringLiteral("Failed to launch %1").arg(app->name) : err;
        successMessage_.clear();
        emit bannerChanged();
        return;
    }

    errorMessage_.clear();
    successMessage_ = QStringLiteral("Launched %1").arg(app->name);
    emit bannerChanged();
}

void AppController::refreshCatalog() {
    if (!services_.packageCatalog || !services_.appDiscovery || isLoading_) {
        return;
    }

    isLoading_ = true;
    emit busyStateChanged();

    auto *catalog = services_.packageCatalog;
    auto *discovery = services_.appDiscovery;
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, catalog, discovery]() {
        const auto pkgResult = catalog->loadInstalledPackages();
        QVector<domain::InstalledApp> apps;
        if (pkgResult.ok()) {
            apps = discovery->discoverApplications(pkgResult.packages);
        }

        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, pkgResult = std::move(pkgResult), apps = std::move(apps)]() mutable {
                if (!self) {
                    return;
                }
                self->isLoading_ = false;
                if (!pkgResult.ok()) {
                    self->errorMessage_ = pkgResult.error;
                    emit self->bannerChanged();
                } else {
                    if (!self->errorMessage_.isEmpty()) {
                        self->errorMessage_.clear();
                        emit self->bannerChanged();
                    }
                    self->pkgListModel_.setPackages(std::move(pkgResult.packages));
                    self->appListModel_.setApplications(std::move(apps));
                    self->applyUpdatesToModels();
                    self->refreshSelectionMaps();
                    emit self->countsChanged();
                }
                emit self->busyStateChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppController::checkUpdates() {
    if (!services_.updateCheck || isCheckingUpdates_) {
        return;
    }

    isCheckingUpdates_ = true;
    emit busyStateChanged();

    auto *updateCheck = services_.updateCheck;
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, updateCheck]() {
        const auto result = updateCheck->checkUpdates();
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, result = std::move(result)]() mutable {
                if (!self) {
                    return;
                }
                self->isCheckingUpdates_ = false;
                if (!result.ok()) {
                    self->errorMessage_ = result.error;
                    self->successMessage_.clear();
                } else {
                    self->errorMessage_.clear();
                    self->cachedUpdates_ = std::move(result.updates);
                    self->applyUpdatesToModels();
                    self->refreshSelectionMaps();
                    emit self->countsChanged();
                }
                self->warningMessage_ = result.warnings.join(QStringLiteral(" "));
                emit self->bannerChanged();
                emit self->busyStateChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppController::checkSelectedUpdate() {
    if (!services_.updateCheck || isCheckingSingleUpdate_ || isMutating_) {
        return;
    }

    std::optional<domain::InstalledPackage> targetPkg;
    QString displayTarget;

    if (activeTab_ == ApplicationsTab) {
        const auto app = appListModel_.findById(selectedAppId_);
        if (!app.has_value()) {
            return;
        }
        displayTarget = app->name;
        if (app->owningPackage.isEmpty()) {
            singleUpdateStatus_ = QStringLiteral("not_managed");
            singleUpdateTargetName_ = app->name;
            singleUpdateTargetVersion_.clear();
            singleUpdateMessage_ = QStringLiteral("Managed outside pacman and AUR");
            emit singleUpdateChanged();
            return;
        }
        targetPkg = pkgListModel_.findByName(app->owningPackage);
    } else {
        targetPkg = pkgListModel_.findByName(selectedPackageName_);
        if (targetPkg.has_value()) {
            displayTarget = targetPkg->name;
        }
    }

    if (!targetPkg.has_value()) {
        return;
    }

    isCheckingSingleUpdate_ = true;
    clearSingleUpdateStatus();
    emit busyStateChanged();

    auto *updateCheck = services_.updateCheck;
    const domain::InstalledPackage pkg = *targetPkg;
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, updateCheck, pkg]() {
        QVector<domain::UpdateCandidate> discoveredOfficial;
        const bool isOfficial = (pkg.repository == domain::PackageRepoKind::Official);
        const auto res = updateCheck->checkSinglePackageUpdate(pkg, isOfficial ? &discoveredOfficial : nullptr);

        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, pkg, res, isOfficial, discoveredOfficial = std::move(discoveredOfficial)]() {
                if (!self) {
                    return;
                }
                self->isCheckingSingleUpdate_ = false;
                self->singleUpdateStatus_ = singleStatusKey(res.status);
                self->singleUpdateTargetName_ = res.packageName;
                self->singleUpdateTargetVersion_ = res.targetVersion;
                self->singleUpdateMessage_ = res.message;

                // Keep cachedUpdates_ in sync with what we just learned.
                if (isOfficial && res.status != domain::SingleUpdateStatus::CheckFailed) {
                    self->cachedUpdates_.removeIf([](const domain::UpdateCandidate &c) {
                        return c.source == domain::UpdateSource::Official;
                    });
                    for (const auto &u : discoveredOfficial) {
                        self->cachedUpdates_.push_back(u);
                    }
                    self->applyUpdatesToModels();
                    self->refreshSelectionMaps();
                    emit self->countsChanged();
                } else if (!isOfficial && res.status != domain::SingleUpdateStatus::CheckFailed) {
                    self->cachedUpdates_.removeIf(
                        [&](const domain::UpdateCandidate &c) { return c.packageName == pkg.name; });
                    if (res.status == domain::SingleUpdateStatus::UpdateAvailable) {
                        self->cachedUpdates_.push_back({
                            .packageName = res.packageName,
                            .currentVersion = res.currentVersion,
                            .targetVersion = res.targetVersion,
                            .source = domain::UpdateSource::Aur,
                        });
                    }
                    self->applyUpdatesToModels();
                    self->refreshSelectionMaps();
                    emit self->countsChanged();
                }

                emit self->singleUpdateChanged();
                emit self->busyStateChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppController::updateSelectedAurPackage() {
    if (!services_.packageMutation || isMutating_) {
        return;
    }

    QString pkgName;
    QString displayName;
    if (activeTab_ == ApplicationsTab) {
        const auto app = appListModel_.findById(selectedAppId_);
        if (!app.has_value() || app->sourceKind != domain::AppSourceKind::AurPackage || app->owningPackage.isEmpty()) {
            return;
        }
        pkgName = app->owningPackage;
        displayName = app->name;
    } else {
        const auto pkg = pkgListModel_.findByName(selectedPackageName_);
        if (!pkg.has_value() || pkg->repository != domain::PackageRepoKind::Aur) {
            return;
        }
        pkgName = pkg->name;
        displayName = pkg->name;
    }

    isMutating_ = true;
    mutationLocker_ = std::make_unique<QEventLoopLocker>();
    operationKind_ = QStringLiteral("update_aur");
    operationTarget_ = pkgName;
    operationDisplayName_ = displayName;
    operationRemovedCount_ = 0;
    operationReclaimedSize_.clear();
    operationLog_.clear();
    operationStatus_ = QStringLiteral("running");
    operationError_.clear();
    requiresTerminalFallback_ = false;
    operationDialogOpen_ = true;
    emit busyStateChanged();
    emit operationDialogChanged();
    emit operationLogChanged();

    auto *pkgMutation = services_.packageMutation;
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, pkgMutation, pkgName]() {
        const auto result = pkgMutation->updateAurPackage(pkgName, [self](const QString &chunk) {
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(
                self,
                [self, chunk]() {
                    if (self) {
                        self->operationLog_ += chunk;
                        emit self->operationLogChanged();
                    }
                },
                Qt::QueuedConnection);
        });
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, pkgName, result]() {
                if (!self) {
                    return;
                }
                if (result.succeeded()) {
                    self->cachedUpdates_.removeIf(
                        [&](const domain::UpdateCandidate &c) { return c.packageName == pkgName; });
                    self->clearSingleUpdateStatus();
                    emit self->countsChanged();
                }
                self->finishMutation(result, true);
            },
            Qt::QueuedConnection);
    });
}

void AppController::requestUninstallSelected() {
    if (isMutating_ || isAnalyzingRemoval_) {
        return;
    }

    if (activeTab_ == ApplicationsTab) {
        const auto app = appListModel_.findById(selectedAppId_);
        if (!app.has_value()) {
            return;
        }
        if (app->sourceKind == domain::AppSourceKind::LocalDesktop) {
            errorMessage_ = QStringLiteral("This local launcher is not managed by pacman or Omarchy web apps.");
            successMessage_.clear();
            emit bannerChanged();
            return;
        }
        if (!services_.removalAnalyzer) {
            return;
        }

        if (app->sourceKind == domain::AppSourceKind::OmarchyWebApp) {
            pendingWebApp_ = *app;
            pendingPlan_ = services_.removalAnalyzer->analyzeWebAppRemoval(*app);
            pendingPlan_.displayName = app->name;
            pendingRemovalPlan_ = planToMap(pendingPlan_);
            removalDialogOpen_ = true;
            emit removalDialogChanged();
            return;
        }

        const QString pkgName = app->owningPackage;
        const QString displayName = app->name;
        if (pkgName.isEmpty()) {
            return;
        }

        isAnalyzingRemoval_ = true;
        pendingWebApp_.reset();
        emit busyStateChanged();

        auto *analyzer = services_.removalAnalyzer;
        const auto appsSnapshot = appListModel_.applications();
        const QPointer<AppController> self(this);

        (void)QtConcurrent::run([self, analyzer, pkgName, displayName, appsSnapshot]() {
            auto plan = analyzer->analyzePackageRemoval(pkgName, appsSnapshot);
            plan.displayName = displayName;
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(
                self,
                [self, plan]() {
                    if (!self) {
                        return;
                    }
                    self->isAnalyzingRemoval_ = false;
                    self->pendingPlan_ = plan;
                    self->pendingRemovalPlan_ = planToMap(plan);
                    self->removalDialogOpen_ = true;
                    emit self->busyStateChanged();
                    emit self->removalDialogChanged();
                },
                Qt::QueuedConnection);
        });
        return;
    }

    // Packages tab removal analysis.
    const auto pkg = pkgListModel_.findByName(selectedPackageName_);
    if (!pkg.has_value() || !services_.removalAnalyzer) {
        return;
    }

    isAnalyzingRemoval_ = true;
    pendingWebApp_.reset();
    emit busyStateChanged();

    auto *analyzer = services_.removalAnalyzer;
    const QString pkgName = pkg->name;
    const auto appsSnapshot = appListModel_.applications();
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, analyzer, pkgName, appsSnapshot]() {
        auto plan = analyzer->analyzePackageRemoval(pkgName, appsSnapshot);
        plan.displayName = pkgName;
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, plan]() {
                if (!self) {
                    return;
                }
                self->isAnalyzingRemoval_ = false;
                self->pendingPlan_ = plan;
                self->pendingRemovalPlan_ = planToMap(plan);
                self->removalDialogOpen_ = true;
                emit self->busyStateChanged();
                emit self->removalDialogChanged();
            },
            Qt::QueuedConnection);
    });
}

void AppController::cancelRemovalDialog() {
    if (!removalDialogOpen_) {
        return;
    }
    removalDialogOpen_ = false;
    pendingWebApp_.reset();
    emit removalDialogChanged();
}

void AppController::confirmRemoval() {
    if (!removalDialogOpen_ || pendingPlan_.blocked || isMutating_) {
        return;
    }

    const domain::RemovalPlan plan = pendingPlan_;
    const std::optional<domain::InstalledApp> webApp = pendingWebApp_;
    removalDialogOpen_ = false;
    pendingWebApp_.reset();
    emit removalDialogChanged();

    const QString displayLabel = plan.displayName.isEmpty() ? plan.targetName : plan.displayName;
    const int removedCount = (plan.targetKind == domain::RemovalTargetKind::WebApp)
        ? 1
        : std::max(1, static_cast<int>(plan.packagesToRemove.size()));
    const QString reclaimedSize = models::formatByteSize(plan.reclaimedBytes);

    if (plan.targetKind == domain::RemovalTargetKind::WebApp) {
        if (!services_.webAppMutation || !webApp.has_value()) {
            return;
        }
        isMutating_ = true;
        mutationLocker_ = std::make_unique<QEventLoopLocker>();
        operationKind_ = QStringLiteral("remove");
        operationTarget_ = plan.targetName;
        operationDisplayName_ = displayLabel;
        operationRemovedCount_ = removedCount;
        operationReclaimedSize_ = reclaimedSize;
        operationLog_.clear();
        operationStatus_ = QStringLiteral("running");
        operationError_.clear();
        requiresTerminalFallback_ = false;
        operationDialogOpen_ = true;
        emit busyStateChanged();
        emit operationDialogChanged();
        emit operationLogChanged();

        auto *webMutation = services_.webAppMutation;
        const QPointer<AppController> self(this);
        (void)QtConcurrent::run([self, webMutation, target = *webApp]() {
            const auto result = webMutation->removeWebApp(target);
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(
                self,
                [self, result]() {
                    if (self) {
                        self->finishMutation(result, true);
                    }
                },
                Qt::QueuedConnection);
        });
        return;
    }

    if (!services_.packageMutation) {
        return;
    }

    isMutating_ = true;
    mutationLocker_ = std::make_unique<QEventLoopLocker>();
    operationKind_ = QStringLiteral("remove");
    operationTarget_ = plan.targetName;
    operationDisplayName_ = displayLabel;
    operationRemovedCount_ = removedCount;
    operationReclaimedSize_ = reclaimedSize;
    operationLog_.clear();
    operationStatus_ = QStringLiteral("running");
    operationError_.clear();
    requiresTerminalFallback_ = false;
    operationDialogOpen_ = true;
    emit busyStateChanged();
    emit operationDialogChanged();
    emit operationLogChanged();

    auto *pkgMutation = services_.packageMutation;
    const QString targetPkg = plan.targetName;
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, pkgMutation, targetPkg]() {
        const auto result = pkgMutation->removePackage(targetPkg, [self](const QString &chunk) {
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(
                self,
                [self, chunk]() {
                    if (self) {
                        self->operationLog_ += chunk;
                        emit self->operationLogChanged();
                    }
                },
                Qt::QueuedConnection);
        });
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, result]() {
                if (self) {
                    self->finishMutation(result, true);
                }
            },
            Qt::QueuedConnection);
    });
}

void AppController::startSystemUpdate() {
    if (!services_.packageMutation || isMutating_) {
        return;
    }

    isMutating_ = true;
    mutationLocker_ = std::make_unique<QEventLoopLocker>();
    operationKind_ = QStringLiteral("update");
    operationTarget_.clear();
    operationDisplayName_.clear();
    operationRemovedCount_ = 0;
    operationReclaimedSize_.clear();
    operationLog_.clear();
    operationStatus_ = QStringLiteral("running");
    operationError_.clear();
    requiresTerminalFallback_ = false;
    operationDialogOpen_ = true;
    emit busyStateChanged();
    emit operationDialogChanged();
    emit operationLogChanged();

    auto *pkgMutation = services_.packageMutation;
    const QPointer<AppController> self(this);

    (void)QtConcurrent::run([self, pkgMutation]() {
        const auto result = pkgMutation->updateSystemAndAur([self](const QString &chunk) {
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(
                self,
                [self, chunk]() {
                    if (self) {
                        self->operationLog_ += chunk;
                        emit self->operationLogChanged();
                    }
                },
                Qt::QueuedConnection);
        });
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self,
            [self, result]() {
                if (self) {
                    if (result.succeeded()) {
                        self->cachedUpdates_.clear();
                        self->clearSingleUpdateStatus();
                        emit self->countsChanged();
                    }
                    self->finishMutation(result, true);
                }
            },
            Qt::QueuedConnection);
    });
}

void AppController::openTerminalFallback() {
    if (!services_.packageMutation) {
        return;
    }
    QString err;
    bool launched = false;
    if (operationKind_ == QStringLiteral("update")) {
        launched = services_.packageMutation->openTerminalFallbackForUpdate(&err);
    } else if (operationKind_ == QStringLiteral("update_aur") && !operationTarget_.isEmpty()) {
        launched = services_.packageMutation->openTerminalFallbackForAurUpdate(operationTarget_, &err);
    } else if (operationKind_ == QStringLiteral("remove") && !operationTarget_.isEmpty()) {
        launched = services_.packageMutation->openTerminalFallbackForRemoval(operationTarget_, &err);
    }
    if (!launched && !err.isEmpty()) {
        operationError_ = err;
        emit operationDialogChanged();
    }
}

void AppController::closeOperationDialog() {
    if (isMutating_ || !operationDialogOpen_) {
        return;
    }
    operationDialogOpen_ = false;
    emit operationDialogChanged();
}

void AppController::dismissBanner() {
    if (errorMessage_.isEmpty() && warningMessage_.isEmpty() && successMessage_.isEmpty()) {
        return;
    }
    errorMessage_.clear();
    warningMessage_.clear();
    successMessage_.clear();
    emit bannerChanged();
}

void AppController::finishMutation(const domain::OperationResult &result, bool refreshOnSuccess) {
    isMutating_ = false;
    mutationLocker_.reset();

    if (operationLog_.isEmpty() && !result.outputLog.isEmpty()) {
        operationLog_ = result.outputLog;
        emit operationLogChanged();
    }

    switch (result.status) {
    case domain::OperationStatus::Succeeded:
        operationStatus_ = QStringLiteral("succeeded");
        operationError_.clear();
        errorMessage_.clear();
        if (operationKind_ == QStringLiteral("remove")) {
            const QString label = operationDisplayName_.isEmpty() ? operationTarget_ : operationDisplayName_;
            successMessage_ = operationReclaimedSize_.isEmpty()
                ? QStringLiteral("%1 was uninstalled.").arg(label)
                : QStringLiteral("%1 was uninstalled (%2 freed).").arg(label, operationReclaimedSize_);
        } else if (operationKind_ == QStringLiteral("update_aur")) {
            const QString label = operationDisplayName_.isEmpty() ? operationTarget_ : operationDisplayName_;
            successMessage_ = QStringLiteral("%1 was updated.").arg(label);
        } else {
            successMessage_ = QStringLiteral("System and AUR packages were updated.");
        }
        emit bannerChanged();
        break;
    case domain::OperationStatus::Cancelled:
        operationStatus_ = QStringLiteral("cancelled");
        operationError_ = result.errorSummary;
        break;
    case domain::OperationStatus::Failed:
        operationStatus_ = QStringLiteral("failed");
        operationError_ = result.errorSummary;
        break;
    }
    requiresTerminalFallback_ = result.requiresTerminalFallback;

    emit busyStateChanged();
    emit operationDialogChanged();

    if (result.succeeded() && refreshOnSuccess) {
        refreshCatalog();
    }
}

void AppController::applyUpdatesToModels() {
    QHash<QString, QString> availableByPackage;
    availableByPackage.reserve(cachedUpdates_.size());
    for (const auto &u : cachedUpdates_) {
        availableByPackage.insert(u.packageName, u.targetVersion);
    }

    auto packages = pkgListModel_.packages();
    for (auto &pkg : packages) {
        pkg.availableVersion = availableByPackage.value(pkg.name);
    }
    pkgListModel_.setPackages(std::move(packages));

    auto apps = appListModel_.applications();
    for (auto &app : apps) {
        app.availableVersion = app.owningPackage.isEmpty() ? QString() : availableByPackage.value(app.owningPackage);
    }
    appListModel_.setApplications(std::move(apps));
}

void AppController::refreshSelectionMaps() {
    if (const auto app = appListModel_.findById(selectedAppId_)) {
        selectedApp_ = appToMap(*app);
    } else if (appFilterModel_.count() > 0) {
        selectedAppId_ = appFilterModel_.idAt(0);
        if (const auto firstApp = appListModel_.findById(selectedAppId_)) {
            selectedApp_ = appToMap(*firstApp);
        } else {
            selectedApp_.clear();
        }
    } else {
        selectedAppId_.clear();
        selectedApp_.clear();
    }
    emit selectedAppChanged();

    if (const auto pkg = pkgListModel_.findByName(selectedPackageName_)) {
        selectedPackage_ = packageToMap(*pkg);
    } else if (pkgFilterModel_.count() > 0) {
        selectedPackageName_ = pkgFilterModel_.nameAt(0);
        if (const auto firstPkg = pkgListModel_.findByName(selectedPackageName_)) {
            selectedPackage_ = packageToMap(*firstPkg);
        } else {
            selectedPackage_.clear();
        }
    } else {
        selectedPackageName_.clear();
        selectedPackage_.clear();
    }
    emit selectedPackageChanged();
}

QVariantMap AppController::appToMap(const domain::InstalledApp &app) {
    return {
        {QStringLiteral("id"), app.id},
        {QStringLiteral("name"), app.name},
        {QStringLiteral("genericName"), app.genericName},
        {QStringLiteral("comment"), app.comment},
        {QStringLiteral("iconName"), app.iconName},
        {QStringLiteral("desktopFilePath"), app.desktopFilePath},
        {QStringLiteral("execCommand"), app.execCommand},
        {QStringLiteral("categories"), app.categories},
        {QStringLiteral("sourceKind"), static_cast<int>(app.sourceKind)},
        {QStringLiteral("isAur"), app.sourceKind == domain::AppSourceKind::AurPackage},
        {QStringLiteral("owningPackage"), app.owningPackage},
        {QStringLiteral("version"), app.version},
        {QStringLiteral("installedBytes"), app.installedBytes},
        {QStringLiteral("formattedSize"), app.installedBytes > 0 ? models::formatByteSize(app.installedBytes) : QString()},
        {QStringLiteral("installDate"), app.installDate},
        {QStringLiteral("hasUpdate"), app.hasUpdate()},
        {QStringLiteral("availableVersion"), app.availableVersion},
        {QStringLiteral("canCheckUpdate"), !app.owningPackage.isEmpty()},
        {QStringLiteral("canUninstall"),
         app.sourceKind == domain::AppSourceKind::OmarchyWebApp || !app.owningPackage.isEmpty()},
    };
}

QVariantMap AppController::packageToMap(const domain::InstalledPackage &pkg) {
    return {
        {QStringLiteral("name"), pkg.name},
        {QStringLiteral("version"), pkg.version},
        {QStringLiteral("description"), pkg.description},
        {QStringLiteral("url"), pkg.url},
        {QStringLiteral("repository"), static_cast<int>(pkg.repository)},
        {QStringLiteral("isAur"), pkg.repository == domain::PackageRepoKind::Aur},
        {QStringLiteral("installReason"), static_cast<int>(pkg.installReason)},
        {QStringLiteral("isOrphan"), pkg.isOrphan},
        {QStringLiteral("installedBytes"), pkg.installedBytes},
        {QStringLiteral("formattedSize"), models::formatByteSize(pkg.installedBytes)},
        {QStringLiteral("installDate"), pkg.installDate},
        {QStringLiteral("requiredBy"), pkg.requiredBy},
        {QStringLiteral("optionalFor"), pkg.optionalFor},
        {QStringLiteral("hasUpdate"), pkg.hasUpdate()},
        {QStringLiteral("availableVersion"), pkg.availableVersion},
        {QStringLiteral("canCheckUpdate"), true},
    };
}

QVariantMap AppController::planToMap(const domain::RemovalPlan &plan) {
    return {
        {QStringLiteral("targetName"), plan.targetName},
        {QStringLiteral("displayName"), plan.displayName.isEmpty() ? plan.targetName : plan.displayName},
        {QStringLiteral("targetKind"), static_cast<int>(plan.targetKind)},
        {QStringLiteral("packagesToRemove"), plan.packagesToRemove},
        {QStringLiteral("affectedApps"), plan.affectedApps},
        {QStringLiteral("reverseDependencies"), plan.reverseDependencies},
        {QStringLiteral("reclaimedBytes"), plan.reclaimedBytes},
        {QStringLiteral("formattedReclaimedSize"), models::formatByteSize(plan.reclaimedBytes)},
        {QStringLiteral("warnings"), plan.warnings},
        {QStringLiteral("blocked"), plan.blocked},
        {QStringLiteral("blockReason"), plan.blockReason},
    };
}

} // namespace oma
