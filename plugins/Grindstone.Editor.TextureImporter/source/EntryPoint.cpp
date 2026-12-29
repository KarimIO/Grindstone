#include <Grindstone.Editor.TextureImporter/include/pch.hpp>

#include <imgui.h>

#include <Editor/EditorManager.hpp>
#include <Editor/PluginSystem/EditorPluginInterface.hpp>
#include <EditorCommon/ResourcePipeline/MetaFile.hpp>
#include <EngineCore/PluginSystem/Interface.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>

#include <Grindstone.Editor.TextureImporter/include/TextureImporter.hpp>
#include <Grindstone.Editor.TextureImporter/include/ThumbnailGenerator.hpp>

using namespace Grindstone;
using namespace Grindstone::Memory;
using namespace Grindstone::Editor::Importers;

Grindstone::ConstHashedString textureImporterName("TextureImporter");

struct TextureImporterRendererState {
	Grindstone::Editor::MetaFile metaFile;
	std::filesystem::path path;
	bool flipRed;
	bool flipGreen;
	bool flipBlue;
	bool flipAlpha;
};

static void* OnSetupTextureImporterRenderer(const std::filesystem::path& path) {
	TextureImporterRendererState* payload = Grindstone::Memory::AllocatorCore::Allocate<TextureImporterRendererState>();
	payload->metaFile = Grindstone::Editor::Manager::GetInstance().GetAssetRegistry().GetMetaFileByPath(path);
	payload->path = path;

	Grindstone::Editor::ImporterSettings& settings = payload->metaFile.GetImporterSettings();
	payload->flipRed = settings.Get("FlipR", true);
	payload->flipGreen = settings.Get("FlipG", true);
	payload->flipBlue = settings.Get("FlipB", true);
	payload->flipAlpha = settings.Get("FlipA", true);

	return payload;
}

static void OnRenderTextureImporterRenderer(void* payload) {
	GS_ASSERT(payload != nullptr);
	TextureImporterRendererState* state = reinterpret_cast<TextureImporterRendererState*>(payload);

	ImGui::Checkbox("Flip Red Channel", &state->flipRed);
	ImGui::Checkbox("Flip Green Channel", &state->flipGreen);
	ImGui::Checkbox("Flip Blue Channel", &state->flipBlue);
	ImGui::Checkbox("Flip Alpha Channel", &state->flipAlpha);

	if (ImGui::Button("Save")) {
		Grindstone::Editor::ImporterSettings& settings = state->metaFile.GetImporterSettings();
		settings.Set("FlipR", state->flipRed);
		settings.Set("FlipG", state->flipGreen);
		settings.Set("FlipB", state->flipBlue);
		settings.Set("FlipA", state->flipBlue);
		state->metaFile.Save(textureImporterVersion);
	}
}

static void OnCleanupTextureImporterRenderer(void* payload) {
	GS_ASSERT(payload != nullptr);

	TextureImporterRendererState* state = reinterpret_cast<TextureImporterRendererState*>(payload);
	Grindstone::Memory::AllocatorCore::Free(state);
}

extern "C" {
	EDITOR_TEXTURE_IMPORTER_EXPORT void InitializeModule(Plugins::Interface* pluginInterface) {
		Grindstone::HashedString::SetHashMap(pluginInterface->GetHashedStringMap());
		Grindstone::Logger::SetLoggerState(pluginInterface->GetLoggerState());
		Grindstone::Memory::AllocatorCore::SetAllocatorState(pluginInterface->GetAllocatorState());
		Grindstone::EngineCore::SetInstance(*pluginInterface->GetEngineCore());

		Plugins::EditorPluginInterface* editorPluginInterface =
			static_cast<Plugins::EditorPluginInterface*>(pluginInterface->GetEditorInterface());

		if (editorPluginInterface != nullptr) {
			Grindstone::Editor::Manager::SetInstance(
				editorPluginInterface->GetEditorInstance());
			ImGui::SetCurrentContext(editorPluginInterface->GetImguiContext());
			editorPluginInterface->RegisterAssetImporter(textureImporterName, Grindstone::Editor::ImporterData{
				.importerVersion = textureImporterVersion,
				.factory = ImportTexture
			});
			editorPluginInterface->MapExtensionToImporterType("png", textureImporterName);
			editorPluginInterface->MapExtensionToImporterType("tga", textureImporterName);
			editorPluginInterface->MapExtensionToImporterType("bmp", textureImporterName);
			editorPluginInterface->MapExtensionToImporterType("psd", textureImporterName);
			editorPluginInterface->MapExtensionToImporterType("jpg", textureImporterName);
			editorPluginInterface->MapExtensionToImporterType("jpeg", textureImporterName);
			if (InitializeTextureThumbnailGenerator()) {
				editorPluginInterface->RegisterThumbnailGenerator(Grindstone::AssetType::Texture, Grindstone::Editor::Importers::GenerateTextureThumbnail);
			}
		}
	}

	EDITOR_TEXTURE_IMPORTER_EXPORT void ReleaseModule(Plugins::Interface* pluginInterface) {
		Plugins::EditorPluginInterface* editorPluginInterface =
			static_cast<Plugins::EditorPluginInterface*>(pluginInterface->GetEditorInterface());

		if (editorPluginInterface != nullptr) {
			editorPluginInterface->DeregisterThumbnailGenerator(Grindstone::AssetType::Texture, Grindstone::Editor::Importers::GenerateTextureThumbnail);
			Grindstone::Editor::Importers::ReleaseTextureThumbnailGenerator();
			editorPluginInterface->UnmapExtensionToImporterType("png");
			editorPluginInterface->UnmapExtensionToImporterType("tga");
			editorPluginInterface->UnmapExtensionToImporterType("bmp");
			editorPluginInterface->UnmapExtensionToImporterType("psd");
			editorPluginInterface->UnmapExtensionToImporterType("jpg");
			editorPluginInterface->UnmapExtensionToImporterType("jpeg");
			editorPluginInterface->DeregisterAssetImporter(textureImporterName);
		}
	}
}
