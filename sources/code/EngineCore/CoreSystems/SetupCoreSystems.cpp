#include "../ECS/SystemRegistrar.hpp"
#include "MatrixCalculationSystem.hpp"
#include "RenderSystem.hpp"

#include "SetupCoreSystems.hpp"

void Grindstone::SetupCoreSystems(Grindstone::ECS::SystemRegistrar* registrar) {
	registrar->RegisterSystem("Matrix Calculation", Grindstone::MatrixCalculationSystem, 200);
	registrar->RegisterEditorSystem("Ed::Matrix Calculation", Grindstone::MatrixCalculationSystem, 200);
	registrar->RegisterSystem("Render", Grindstone::RenderSystem, 800);
}
