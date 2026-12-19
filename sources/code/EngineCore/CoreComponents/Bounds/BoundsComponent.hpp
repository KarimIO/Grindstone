#pragma once

#include <Common/Math.hpp>

#include "EngineCore/Reflection/ComponentReflection.hpp"

namespace Grindstone {
	struct BoundsComponent {
		Math::Float3 worldCenter = Math::Float3(0.0f, 0.0f, 0.0f);
		Math::Float3 worldExtents = Math::Float3(0.f, 0.f, 0.f);
		Math::Float3 localCenter = Math::Float3(0.0f, 0.0f, 0.0f);
		Math::Float3 localExtents = Math::Float3(0.f, 0.f, 0.f);

		REFLECT("Bounds")
	};
}
