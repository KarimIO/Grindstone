#include <Common/Profiling.hpp>
#include <EngineCore/CoreComponents/Bounds/BoundsComponent.hpp>
#include <EngineCore/CoreComponents/Matrix/MatrixComponent.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include <Grindstone.Renderables.3D/include/BoundsCalculationSystem.hpp>
#include <Grindstone.Renderables.3D/include/Components/MeshComponent.hpp>
#include <Grindstone.Renderables.3D/include/Components/SkeletalMeshComponent.hpp>

void Grindstone::BoundsCalculationSystem(Grindstone::WorldContextSet& worldContextSet) {
	GRIND_PROFILE_SCOPE("BoundsCalculationSystem");

	entt::registry& registry = worldContextSet.GetEntityRegistry();
	auto view3d = registry.view<entt::entity, const Grindstone::MatrixComponent, const MeshComponent, Grindstone::BoundsComponent>();

	view3d.each(
		[](
			entt::entity entity,
			const MatrixComponent& matrixComponent,
			const MeshComponent& meshComponent,
			BoundsComponent& boundsComponent
		) {
			const Mesh3dAsset* mesh = meshComponent.mesh.Get();
			if (mesh == nullptr) {
				return;
			}

			auto centerAABB = (mesh->boundingData.minAABB + mesh->boundingData.maxAABB) * 0.5f;
			auto extentsAABB = (mesh->boundingData.maxAABB - mesh->boundingData.minAABB) * 0.5f;

			const Math::Matrix4& m = matrixComponent.worldMatrix;
			glm::mat3 absM(glm::abs(m[0]), glm::abs(m[1]), glm::abs(m[2])); // Absolute value per column
			boundsComponent.worldCenter = glm::vec3(m * glm::vec4(centerAABB, 1.0f));
			boundsComponent.worldExtents = absM * extentsAABB;
		}
	);
	
	auto viewSkeletal = registry.view<entt::entity, const Grindstone::MatrixComponent, const SkeletalMeshComponent, Grindstone::BoundsComponent>();
	viewSkeletal.each(
		[](
			entt::entity entity,
			const MatrixComponent& matrixComponent,
			const SkeletalMeshComponent& meshComponent,
			BoundsComponent& boundsComponent
		) {
			const Mesh3dAsset* mesh = meshComponent.mesh.Get();
			if (mesh == nullptr) {
				return;
			}

			auto centerAABB = (mesh->boundingData.minAABB + mesh->boundingData.maxAABB) * 0.5f;
			auto extentsAABB = (mesh->boundingData.maxAABB - mesh->boundingData.minAABB) * 0.5f;

			const Math::Matrix4& m = matrixComponent.worldMatrix;
			glm::mat3 absM(glm::abs(m[0]), glm::abs(m[1]), glm::abs(m[2])); // Absolute value per column
			boundsComponent.worldCenter = glm::vec3(m * glm::vec4(centerAABB, 1.0f));
			boundsComponent.worldExtents = absM * extentsAABB;
		}
	);
}
