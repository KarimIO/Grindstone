#pragma once

#include <Common/Rendering/RenderViewData.hpp>

namespace Grindstone::Renderer {
	struct CullingFrustum {
		glm::vec4 planes[6];
	};

	struct AABB {
		glm::vec3 center;
		glm::vec3 extents;
	};

	struct OBB {
		glm::vec3 center = {};
		glm::vec3 extents = {};
		glm::vec3 axes[3] = {};
	};

	bool IsInFrustum(const CullingFrustum& frustum, const AABB& aabb);
	CullingFrustum CreateFrustum(const Grindstone::Rendering::RenderViewData& renderViewData);
}
