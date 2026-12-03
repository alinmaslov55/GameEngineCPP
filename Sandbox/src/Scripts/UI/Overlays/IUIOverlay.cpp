#include "Scripts/UI/Overlays/IUIOverlay.h"

namespace Sandbox::UI {

bool IUIOverlay::PausesSimulation() const noexcept {
    return false;
}

} // namespace Sandbox::UI
