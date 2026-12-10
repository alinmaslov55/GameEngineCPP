#include "Scripts/UI/Overlays/IUIOverlay.h"

namespace Sandbox::UI {

bool IUIOverlay::PausesSimulation() const noexcept {
    return false;
}

bool IUIOverlay::IsCancellable() const noexcept {
    return true;
}

Engine::GameObject* IUIOverlay::GetInitialFocusButton(Engine::Scene& /*scene*/) const noexcept {
    return nullptr;
}

} // namespace Sandbox::UI
