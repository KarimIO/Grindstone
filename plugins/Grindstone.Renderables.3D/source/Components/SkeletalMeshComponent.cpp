#include <Common/Graphics/Core.hpp>

#include <EngineCore/Reflection/ComponentReflection.hpp>

#include <Grindstone.Renderables.3D/include/Components/SkeletalMeshComponent.hpp>

using namespace Grindstone;

REFLECT_STRUCT_BEGIN(SkeletalMeshComponent)
	REFLECT_STRUCT_MEMBER(mesh)
	REFLECT_NO_SUBCAT()
REFLECT_STRUCT_END()

void SkeletalMeshComponent::Destroy(Grindstone::WorldContextSet& cxtSet, entt::entity entity) {
	SkeletalMeshComponent& meshComponent = cxtSet.GetEntityRegistry().get<SkeletalMeshComponent>(entity);
	meshComponent.mesh.Release();

	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	Grindstone::GraphicsAPI::Core* graphicsCore = engineCore.GetGraphicsCore();

	graphicsCore->DeleteBuffer(meshComponent.vertexPositionBuffer);
	graphicsCore->DeleteBuffer(meshComponent.vertexNormalBuffer);
	graphicsCore->DeleteBuffer(meshComponent.vertexTangentBuffer);
	graphicsCore->DeleteBuffer(meshComponent.vertexCountBuffer);
	graphicsCore->DeleteVertexArrayObject(meshComponent.skinnedVertexArrayObject);
	graphicsCore->DeleteDescriptorSet(meshComponent.skinningDescriptorSet);
}
