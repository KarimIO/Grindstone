#include "EngineCore/ECS/ComponentRegistrar.hpp"
#include "setupCoreComponents.hpp"

#include "Bounds/BoundsComponent.hpp"
#include "Camera/CameraComponent.hpp"
#include "EnvironmentMap/EnvironmentMapComponent.hpp"
#include "Lights/DirectionalLightComponent.hpp"
#include "Lights/PointLightComponent.hpp"
#include "Lights/SpotLightComponent.hpp"
#include "Matrix/MatrixComponent.hpp"
#include "Parent/ParentComponent.hpp"
#include "Tag/TagComponent.hpp"
#include "Transform/TransformComponent.hpp"

using namespace Grindstone;

REFLECT_STRUCT_BEGIN(BoundsComponent)
REFLECT_NO_SUBCAT()
REFLECT_STRUCT_END()

REFLECT_STRUCT_BEGIN(MatrixComponent)
REFLECT_NO_SUBCAT()
REFLECT_STRUCT_END()

void Grindstone::SetupCoreComponents(ECS::ComponentRegistrar* registrar) {
	registrar->RegisterComponent<Grindstone::BoundsComponent>();
	registrar->RegisterComponent<Grindstone::MatrixComponent>();
	registrar->RegisterComponent<Grindstone::TagComponent>();
	registrar->RegisterComponent<Grindstone::TransformComponent>();
	registrar->RegisterComponent<Grindstone::ParentComponent>();
	registrar->RegisterComponent<Grindstone::CameraComponent>();
	registrar->RegisterComponent<Grindstone::SpotLightComponent>();
	registrar->RegisterComponent<Grindstone::PointLightComponent>();
	registrar->RegisterComponent<Grindstone::DirectionalLightComponent>();
	registrar->RegisterComponent<Grindstone::EnvironmentMapComponent>();
}
