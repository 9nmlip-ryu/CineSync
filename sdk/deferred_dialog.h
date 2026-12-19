#pragma once
#include <QPointer>
#include <QScopeGuard>
#include <QTimer>
#include <utility>

// Keep this as a member of the receiving QObject, never of a list delegate.
// A nested dialog loop may process the destruction of the original QML button.
// Return from its signal first, and coalesce clicks until the dialog closes.
class DeferredDialog final {
    bool pending=false;
public:
    bool busy() const { return pending; }
    template<class F> void open(QObject *owner,F run){
        if(pending)return;
        pending=true;
        QTimer::singleShot(0,owner,[this,guard=QPointer<QObject>(owner),run=std::move(run)]{
            const auto reset=qScopeGuard([&]{if(guard)pending=false;});
            run();
        });
    }
};
