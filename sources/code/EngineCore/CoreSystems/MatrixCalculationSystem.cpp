#include <Common/Profiling.hpp>
#include <EngineCore/CoreComponents/Matrix/MatrixComponent.hpp>
#include <EngineCore/CoreComponents/Parent/ParentComponent.hpp>
#include <EngineCore/CoreComponents/Transform/TransformComponent.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include "MatrixCalculationSystem.hpp"

static void BuildChildMatrices(const glm::mat4& parentWorldMatrix, entt::registry& registry, entt::entity parentEntity) {
	auto view = registry.view<entt::entity, const Grindstone::ParentComponent, Grindstone::MatrixComponent>();
	
	view.each(
		[&](
			entt::entity entity,
			const Grindstone::ParentComponent& parentComponent,
			Grindstone::MatrixComponent& matrixComponent
		) {
			if (parentComponent.parentEntity == parentEntity) {
				matrixComponent.worldMatrix = parentWorldMatrix * matrixComponent.localMatrix;
				BuildChildMatrices(matrixComponent.worldMatrix, registry, entity);
			}
		}
	);
}

void Grindstone::MatrixCalculationSystem(Grindstone::WorldContextSet& worldContextSet) {
	GRIND_PROFILE_SCOPE("MatrixCalculationSystem");

	entt::registry& registry = worldContextSet.GetEntityRegistry();
	auto transformMatrixView = registry.view<entt::entity, const TransformComponent, MatrixComponent>();

	transformMatrixView.each(
		[](
			entt::entity entity,
			const TransformComponent& transformComponent,
			MatrixComponent& matrixComponent
		) {
			matrixComponent.localMatrix = transformComponent.GetTransformMatrix();
		}
	);
	
	auto parentMatrixView = registry.view<entt::entity, const ParentComponent, MatrixComponent>();
	parentMatrixView.each(
		[&](
			entt::entity entity,
			const Grindstone::ParentComponent& parentComponent,
			Grindstone::MatrixComponent& matrixComponent
		) {
			if (parentComponent.parentEntity == entt::null) {
				matrixComponent.worldMatrix = matrixComponent.localMatrix;
				BuildChildMatrices(matrixComponent.worldMatrix, registry, entity);
			}
		}
	);
}
