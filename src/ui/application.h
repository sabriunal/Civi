// What the application and its tests set up in the same way
#pragma once

#include "backend.h"
#include "core/i18n.h"

#include <QQmlApplicationEngine>

#include <memory>

namespace civi {

/// Call before creating the application object.
void setupStyle();
/// Call after creating the application object.
void setupApplication();

/// Loads the interface. The backend has to outlive the engine.
std::unique_ptr<QQmlApplicationEngine> createEngine(Backend &backend);

} // namespace civi
