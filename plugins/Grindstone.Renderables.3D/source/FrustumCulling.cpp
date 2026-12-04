#include <glm/gtx/transform.hpp>

#include <Grindstone.Renderables.3D/include/FrustumCulling.hpp>

using namespace Grindstone;

Grindstone::Renderer::CullingFrustum Grindstone::Renderer::CreateFrustum(const Grindstone::Rendering::RenderViewData& renderViewData) {
	glm::mat4 t = glm::transpose(renderViewData.projectionMatrix * renderViewData.viewMatrix);
	CullingFrustum frustum{};
	frustum.planes[0] = t[3] + t[0]; // left
	frustum.planes[1] = t[3] - t[0]; // right
	frustum.planes[2] = t[3] + t[1]; // bottom
	frustum.planes[3] = t[3] - t[1]; // top
	frustum.planes[4] = t[2];		 // near
	frustum.planes[5] = t[3] - t[2]; // far
	return frustum;
}

bool Grindstone::Renderer::IsInFrustum(const CullingFrustum& frustum, const AABB& aabb) {
	for (int i = 0; i < 6; i++) {
		glm::vec3 n(frustum.planes[i]);
		float dotCenter = glm::dot(n, aabb.center);
		float dotExtents = glm::dot(glm::abs(n), aabb.extents);
		if (dotCenter + frustum.planes[i].w + dotExtents < 0.0f) {
			return false;
		}
	}
	return true;
}
