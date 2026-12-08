#pragma once

#include <QObject>

namespace oma {

// Thin presentation facade exposed to QML.
// Holds reactive UI state and delegates domain operations to services.
class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int activeTab READ activeTab WRITE setActiveTab NOTIFY activeTabChanged)

public:
    enum Tab {
        ApplicationsTab = 0,
        PackagesTab = 1,
    };
    Q_ENUM(Tab)

    explicit AppController(QObject *parent = nullptr);

    int activeTab() const { return activeTab_; }
    Q_INVOKABLE void setActiveTab(int tab);

signals:
    void activeTabChanged();

private:
    int activeTab_ = ApplicationsTab;
};

} // namespace oma
