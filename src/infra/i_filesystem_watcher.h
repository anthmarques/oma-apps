#pragma once

#include <QObject>

namespace oma::infra {

// Abstract event-driven watcher for external package and application changes.
class IFilesystemWatcher : public QObject {
    Q_OBJECT

public:
    explicit IFilesystemWatcher(QObject *parent = nullptr) : QObject(parent) {}
    ~IFilesystemWatcher() override = default;

    virtual void start() = 0;
    virtual void stop() = 0;

signals:
    void packagesChanged();
    void applicationsChanged();
};

} // namespace oma::infra
