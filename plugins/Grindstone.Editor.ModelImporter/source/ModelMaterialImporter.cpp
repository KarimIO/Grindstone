#include <fstream>

#include <Common/ResourcePipeline/Uuid.hpp>
#include <Editor/AssetRegistry.hpp>

#include <Grindstone.Editor.ModelImporter/include/ModelMaterialImporter.hpp>

using namespace Grindstone::Editor::Importers;

static void ImportTextureAndMakeOutputStr(Grindstone::Editor::AssetRegistry& assetRegistry, std::string textureName, std::filesystem::path& inputTexturePath, std::vector<std::string>& arr) {
	if (inputTexturePath == "" || !std::filesystem::exists(inputTexturePath)) {
		return;
	}

	Grindstone::Uuid textureUuid = assetRegistry.Import(inputTexturePath);

	arr.push_back("\t\t\"" + textureName + "\": \"" + textureUuid.ToString());
}

static void CreateStandardOrCutoutMaterial(Grindstone::Editor::AssetRegistry& assetRegistry, StandardMaterialCreateInfo& createInfo, std::filesystem::path outputPath) {
	std::filesystem::path p = outputPath;

	std::ofstream output(outputPath);

	output << "{\n";

	output << "\t\"name\": \"" << createInfo.materialName << "\",\n";

	if (createInfo.doubleSided) {
		output << "\t\"shader\": \"e8a4f2bf-9bca-46d5-a28e-7aa8344be341\",\n";
	}
	else if (createInfo.alphaMode == AlphaMode::Blend) {
		output << "\t\"shader\": \"71c8a859-dd91-4dc5-9e77-5315282a7a55\",\n";
	}
	else if (createInfo.alphaMode == AlphaMode::Cutoff) {
		output << "\t\"shader\": \"7377f906-24a0-4052-ae48-e4c0a2cd3d4f\",\n";
	}
	else {
		output << "\t\"shader\": \"ad5ad34e-2017-487d-b2c3-489e26e63b3e\",\n";
	}

	output << "\t\"parameters\": {\n";
	{
		output << "\t\t\"color\": [1, 1, 1, 1]\n";
	}
	output << "\t},\n";

	output << "\t\"samplers\": {\n";
	{
		std::vector<std::string> textures;
		ImportTextureAndMakeOutputStr(assetRegistry, "albedoTexture", createInfo.albedoPath, textures);
		ImportTextureAndMakeOutputStr(assetRegistry, "normalTexture", createInfo.normalPath, textures);
		ImportTextureAndMakeOutputStr(assetRegistry, "occlusionRoughnessMetalnessTexture", createInfo.occlusionRoughnessMetalnessPath, textures);
		ImportTextureAndMakeOutputStr(assetRegistry, "emissiveTexture", createInfo.emissivePath, textures);

		for (size_t i = 0; i < textures.size(); ++i) {
			output << textures[i];

			if (i != textures.size() - 1) {
				output << "\",\n";
			}
			else {
				output << "\"\n";
			}
		}
	}
	output << "\t}\n";

	output << "}";
	output.close();
}

void Grindstone::Editor::Importers::CreateStandardMaterial(Grindstone::Editor::AssetRegistry& assetRegistry, StandardMaterialCreateInfo& ci, std::filesystem::path path) {
	CreateStandardOrCutoutMaterial(assetRegistry, ci, path);
}
