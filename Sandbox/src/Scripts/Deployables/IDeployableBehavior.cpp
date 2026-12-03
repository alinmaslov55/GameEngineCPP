#include "Scripts/Deployables/IDeployableBehavior.h"

namespace Sandbox {

void IDeployableBehavior::OnStart(Engine::GameObject& /*go*/) {}

void IDeployableBehavior::OnUpdate(Engine::GameObject& /*go*/, float /*dt*/) {}

void IDeployableBehavior::OnTriggerEnter2D(Engine::GameObject& /*go*/, Engine::GameObject* /*other*/) {}

void IDeployableBehavior::OnCollisionEnter2D(Engine::GameObject& /*go*/, const Engine::Collision2DInfo& /*info*/) {}

} // namespace Sandbox
