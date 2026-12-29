#pragma once

#include <filesystem>

namespace Grindstone::Editor::Importers {
	enum class AlphaMode {
		Opaque,
		Cutoff,
		Blend
	};

	struct StandardMaterialCreateInfo {
		std::string materialName = "";
		std::filesystem::path albedoPath;
		std::filesystem::path normalPath;
		std::filesystem::path occlusionRoughnessMetalnessPath;
		std::filesystem::path emissivePath;
		float albedoColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		float metalness = 0.0f;
		float roughness = 0.5f;
		bool doubleSided = true;
		AlphaMode alphaMode = AlphaMode::Opaque;
	};

	void CreateStandardMaterial(Grindstone::Editor::AssetRegistry& assetRegistry, StandardMaterialCreateInfo& ci, std::filesystem::path path);
}
