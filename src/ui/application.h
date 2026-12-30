// What the application and its tests set up in the same way
#pragma once

#include "backend.h"
#include "core/i18n.h"

#include <QQmlApplicationEngine>

#include <memory>
#include <vector>

namespace civi {

/// Call before creating the application object.
void setupStyle();
/// Call after creating the application object.
void setupApplication();

/// Loads the interface. The backend has to outlive the engine.
std::unique_ptr<QQmlApplicationEngine> createEngine(Backend &backend);

/// The main windows. Each has its own repository, and all of them end with the last one.
class Windows
{
public:
    /// Opens the repository in `folder` before the window is there, so that the list of
    /// repositories does not appear first. Returns null if the interface could not be loaded.
    Backend *open(const QString &folder = {});
    size_t count() const { return m_windows.size(); }

private:
    struct Window {
        std::unique_ptr<Backend> backend;
        std::unique_ptr<QQmlApplicationEngine> engine; // goes first
    };
    void close(const Backend *backend);

    std::vector<Window> m_windows;
};

} // namespace civi
