#pragma once

#include <glm/gtx/transform.hpp>
#include <glm/gtx/quaternion.hpp>

#include "EngineCore/Reflection/ComponentReflection.hpp"

#include <Common/Math.hpp>

namespace Grindstone {
	// Contains matrices which can be baked when dirty.
	struct MatrixComponent {
		Math::Matrix4 localMatrix;
		Math::Matrix4 worldMatrix;
		bool isDirty;

		REFLECT("Matrix")
	};
}
