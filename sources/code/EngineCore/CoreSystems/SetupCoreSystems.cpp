#include "../ECS/SystemRegistrar.hpp"
#include "MatrixCalculationSystem.hpp"
#include "RenderSystem.hpp"

#include "SetupCoreSystems.hpp"

void Grindstone::SetupCoreSystems(Grindstone::ECS::SystemRegistrar* registrar) {
	registrar->RegisterSystem("Render", Grindstone::RenderSystem, 800);
}
