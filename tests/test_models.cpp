#include <QtTest>

#include "models/application_filter_model.h"
#include "models/application_list_model.h"
#include "models/package_filter_model.h"
#include "models/package_list_model.h"

class ModelTests : public QObject {
    Q_OBJECT

private slots:
    void filtersAndSortsApplications() {
        oma::models::ApplicationListModel source;
        source.setApplications({
            {
                .id = QStringLiteral("firefox"),
                .name = QStringLiteral("Firefox"),
                .comment = QStringLiteral("Web Browser"),
                .categories = {QStringLiteral("Network")},
                .sourceKind = oma::domain::AppSourceKind::NativePackage,
                .owningPackage = QStringLiteral("firefox"),
                .installedBytes = 250LL * 1024 * 1024,
            },
            {
                .id = QStringLiteral("spotify"),
                .name = QStringLiteral("Spotify"),
                .comment = QStringLiteral("Music streaming"),
                .sourceKind = oma::domain::AppSourceKind::AurPackage,
                .owningPackage = QStringLiteral("spotify"),
                .installedBytes = 900LL * 1024 * 1024,
            },
            {
                .id = QStringLiteral("YouTube"),
                .name = QStringLiteral("YouTube"),
                .comment = QStringLiteral("Video"),
                .sourceKind = oma::domain::AppSourceKind::OmarchyWebApp,
                .installedBytes = 0,
            },
        });

        oma::models::ApplicationFilterModel proxy;
        proxy.setSourceModel(&source);
        QCOMPARE(proxy.count(), 3);
        QCOMPARE(proxy.idAt(0), QStringLiteral("firefox"));

        // Sort by size puts Spotify (900 MiB) first.
        proxy.setSortBy(oma::models::ApplicationFilterModel::SortBySize);
        QCOMPARE(proxy.idAt(0), QStringLiteral("spotify"));
        QCOMPARE(proxy.idAt(1), QStringLiteral("firefox"));

        // Filter by Web Apps.
        proxy.setSourceFilter(oma::models::ApplicationFilterModel::WebAppSources);
        QCOMPARE(proxy.count(), 1);
        QCOMPARE(proxy.idAt(0), QStringLiteral("YouTube"));

        // Search matches categories and owning package.
        proxy.setSourceFilter(oma::models::ApplicationFilterModel::AllSources);
        proxy.setSearchText(QStringLiteral("network"));
        QCOMPARE(proxy.count(), 1);
        QCOMPARE(proxy.idAt(0), QStringLiteral("firefox"));
    }

    void filtersAndSortsPackages() {
        oma::models::PackageListModel source;
        source.setPackages({
            {
                .name = QStringLiteral("bash"),
                .version = QStringLiteral("5.3-1"),
                .description = QStringLiteral("Bourne Again shell"),
                .repository = oma::domain::PackageRepoKind::Official,
                .installReason = oma::domain::InstallReason::Dependency,
                .installedBytes = 10LL * 1024 * 1024,
                .installDate = QDateTime(QDate(2026, 10, 1), QTime(10, 0)),
            },
            {
                .name = QStringLiteral("firefox"),
                .version = QStringLiteral("134.0-1"),
                .description = QStringLiteral("Web Browser"),
                .repository = oma::domain::PackageRepoKind::Official,
                .installReason = oma::domain::InstallReason::Explicit,
                .installedBytes = 250LL * 1024 * 1024,
                .installDate = QDateTime(QDate(2026, 11, 10), QTime(10, 0)),
                .availableVersion = QStringLiteral("134.0.1-1"),
            },
            {
                .name = QStringLiteral("spotify"),
                .version = QStringLiteral("1.2-1"),
                .description = QStringLiteral("Music player"),
                .repository = oma::domain::PackageRepoKind::Aur,
                .installReason = oma::domain::InstallReason::Explicit,
                .installedBytes = 900LL * 1024 * 1024,
                .installDate = QDateTime(QDate(2026, 12, 1), QTime(10, 0)),
            },
            {
                .name = QStringLiteral("liborphan"),
                .version = QStringLiteral("0.1-1"),
                .description = QStringLiteral("Unused lib"),
                .repository = oma::domain::PackageRepoKind::Official,
                .installReason = oma::domain::InstallReason::Dependency,
                .isOrphan = true,
                .installedBytes = 500LL * 1024,
                .installDate = QDateTime(QDate(2026, 9, 1), QTime(10, 0)),
            },
        });

        oma::models::PackageFilterModel proxy;
        proxy.setSourceModel(&source);

        // Default scope is Explicit (firefox + spotify).
        QCOMPARE(proxy.scopeFilter(), static_cast<int>(oma::models::PackageFilterModel::ExplicitScope));
        QCOMPARE(proxy.count(), 2);

        proxy.setScopeFilter(oma::models::PackageFilterModel::UpdatableScope);
        QCOMPARE(proxy.count(), 1);
        QCOMPARE(proxy.nameAt(0), QStringLiteral("firefox"));

        proxy.setScopeFilter(oma::models::PackageFilterModel::AurScope);
        QCOMPARE(proxy.count(), 1);
        QCOMPARE(proxy.nameAt(0), QStringLiteral("spotify"));

        proxy.setScopeFilter(oma::models::PackageFilterModel::OrphansScope);
        QCOMPARE(proxy.count(), 1);
        QCOMPARE(proxy.nameAt(0), QStringLiteral("liborphan"));

        proxy.setScopeFilter(oma::models::PackageFilterModel::AllScope);
        QCOMPARE(proxy.count(), 4);

        // Sort by install date puts newest (spotify) first.
        proxy.setSortBy(oma::models::PackageFilterModel::SortByInstallDate);
        QCOMPARE(proxy.nameAt(0), QStringLiteral("spotify"));
        QCOMPARE(proxy.nameAt(1), QStringLiteral("firefox"));

        // Search filters by description.
        proxy.setSearchText(QStringLiteral("bourne"));
        QCOMPARE(proxy.count(), 1);
        QCOMPARE(proxy.nameAt(0), QStringLiteral("bash"));
    }
};

QTEST_MAIN(ModelTests)
#include "test_models.moc"
