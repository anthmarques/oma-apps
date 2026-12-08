#include "controllers/app_controller.h"

namespace oma {

AppController::AppController(QObject *parent) : QObject(parent) {}

void AppController::setActiveTab(int tab) {
    if (tab != ApplicationsTab && tab != PackagesTab)
        return;
    if (activeTab_ == tab)
        return;
    activeTab_ = tab;
    emit activeTabChanged();
}

} // namespace oma
