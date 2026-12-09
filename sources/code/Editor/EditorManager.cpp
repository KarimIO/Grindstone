#include <filesystem>
#include <functional>
#include <iostream>
#include <string>
#include <Windows.h>

#include <Common/Console/Cvars.hpp>
#include <Common/Event/BaseEvent.hpp>
#include <Common/Event/EventType.hpp>
#include <Common/Event/KeyEvent.hpp>
#include <Common/Event/KeyPressCode.hpp>
#include <Common/Input/CursorMode.hpp>
#include <Common/Input/InputInterface.hpp>
#include <Common/ResourcePipeline/AssetType.hpp>
#include <Common/Utilities/ModuleLoading.hpp>
#include <Editor/Commands/CommandList.hpp>
#include <Editor/ImguiEditor/ImguiEditor.hpp>
#include <Editor/Importers/ImporterManager.hpp>
#include <Editor/ScriptBuilder/CSharpBuildManager.hpp>
#include <Editor/PluginSystem/EditorPluginInterface.hpp>
#include <Editor/PluginSystem/EditorPluginManager.hpp>
#include <Editor/ImguiEditor/ViewportPanel.hpp>
#include <EngineCore/EngineCore.hpp>
#include <EngineCore/Scenes/Manager.hpp>
#include <EngineCore/Events/Dispatcher.hpp>
#include <EngineCore/PluginSystem/Interface.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>
#include <EngineCore/WorldContext/WorldContextManager.hpp>
#include <Common/Logger.hpp>
#include <EngineCore/Rendering/RenderingPipeline.hpp>

#include <Common/Profiling.hpp>
#include <Editor/RendererFeatures/Gizmos.hpp>
#include <Editor/RendererFeatures/Grid.hpp>
#include <Editor/RendererFeatures/MousePick.hpp>
#include <Editor/RendererFeatures/SelectionOutline.hpp>
#include "AssetRegistry.hpp"
#include "AssetTemplateRegistry.hpp"
#include "EditorCamera.hpp"
#include "EditorManager.hpp"
#include "FileAssetLoader.hpp"
#include "FileManager.hpp"
#include "GitManager.hpp"
#include "Selection.hpp"
#include "TaskSystem.hpp"

using namespace Grindstone;
using namespace Grindstone::Editor;
using namespace Grindstone::Memory;

static Grindstone::Editor::Manager* editorManagerInstance = nullptr;

Grindstone::Importers::ImporterManager& Manager::GetImporterManager() {
	return importerManager;
}

ImguiEditor::ImguiEditor& Manager::GetImguiEditor() {
	return *imguiEditor;
}

AssetRegistry& Grindstone::Editor::Manager::GetAssetRegistry() {
	return assetRegistry;
}

CommandList& Manager::GetCommandList() {
	return commandList;
}

GitManager& Manager::GetGitManager() {
	return gitManager;
}

Selection& Manager::GetSelection() {
	return selection;
}

TaskSystem& Manager::GetTaskSystem() {
	return taskSystem;
}

AssetTemplateRegistry& Manager::GetAssetTemplateRegistry() {
	return assetTemplateRegistry;
}

Grindstone::Editor::ThumbnailManager& Manager::GetThumbnailManager() {
	return thumbnailManager;
}

FileManager& Manager::GetFileManager() {
	return GetInstance().fileManager;
}

ScriptBuilder::CSharpBuildManager& Manager::GetCSharpBuildManager() {
	return csharpBuildManager;
}

EngineCore& Manager::GetEngineCore() {
	return *GetInstance().engineCore;
}

bool Manager::Initialize(const std::unordered_map<std::string, std::string>& cmdLineArgs, std::filesystem::path projectPath) {
	this->projectPath = projectPath;
	compiledAssetsPath = this->projectPath / "compiledAssets";
	engineBinariesPath = std::filesystem::current_path();

	fileManager.Initialize();
	assetRegistry.Initialize(projectPath);

	if (!LoadEngine()) {
		return false;
	}

	if (!SetupImguiEditor()) {
		return false;
	}

	engineCore->GetPluginManager()->LoadPluginsByStage("EditorEarly");

	std::string materialContent = "{\n\t\"name\": \"New Material\",\n\t\"shader\": \"\"\n}";
	assetTemplateRegistry.RegisterTemplate(
		AssetType::Material,
		"Material", ".gmat",
		reinterpret_cast<const void*>(materialContent.c_str()), materialContent.size()
	);

	importerManager.Initialize();

	engineCore->GetPluginManager()->LoadPluginsByStage("EditorAssetImportEarly");
	thumbnailManager.Initialize();
	engineCore->GetPluginManager()->LoadPluginsByStage("EditorAssetImportLate");

	while (taskSystem.HasRunningTasks()) {
		Sleep(100);
	}
	taskSystem.CullDoneTasks();

	// TODO: This might not be necessary or desirable - make it an option.
	fileManager.CleanupStaleFiles();

	assetRegistry.WriteFile();
	gitManager.Initialize();

	engineCore->GetPluginManager()->LoadPluginsByStage("EditorAssetRegistryInitialization");

	editorWorldContext = engineCore->GetWorldContextManager()->Create("Editor");

	engineCore->GetPluginManager()->LoadPluginsByStage("EditorBeforeSceneInitialization");
	engineCore->InitializeScene(true);
	engineCore->GetPluginManager()->LoadPluginsByStage("EditorAfterSceneInitialization");

	engineCore->ShowMainWindow();

	InitializeQuitCommands();

	imguiEditor->CreateWindows();

	Grindstone::Renderer::RenderingPipeline* renderingPipeline = engineCore->GetRenderingPipeline();
	renderingPipeline->RegisterFeature(AllocatorCore::Allocate<Editor::RendererFeatures::Grid>());
	renderingPipeline->RegisterFeature(AllocatorCore::Allocate<Editor::RendererFeatures::Gizmos>());
	renderingPipeline->RegisterFeature(AllocatorCore::Allocate<Editor::RendererFeatures::MousePick>());
	renderingPipeline->RegisterFeature(AllocatorCore::Allocate<Editor::RendererFeatures::SelectionOutline>());

	engineCore->GetPluginManager()->LoadPluginsByStage("EditorAfterUiSetup");

	return true;
}

void Manager::InitializeQuitCommands() {
	Events::Dispatcher* dispatcher = engineCore->GetEventDispatcher();
	dispatcher->AddEventListener(Grindstone::Events::EventType::KeyPress, std::bind(&Manager::OnKeyPress, this, std::placeholders::_1));
	dispatcher->AddEventListener(Grindstone::Events::EventType::WindowTryQuit, std::bind(&Manager::OnTryQuit, this, std::placeholders::_1));
	dispatcher->AddEventListener(Grindstone::Events::EventType::WindowForceQuit, std::bind(&Manager::OnForceQuit, this, std::placeholders::_1));
}

bool Manager::SetupImguiEditor() {
	imguiEditor = AllocatorCore::Allocate<ImguiEditor::ImguiEditor>(engineCore);
	return true;
}

#include <Common/Window/WindowManager.hpp>

void Manager::Run() {
	std::array<uint64_t, 32 * 3> allTimestamps;

	while (!shouldClose) {
		GRIND_PROFILE_BEGIN_SESSION("Grindstone Running", projectPath / "log/grind-profile-run.json");
		switch (playMode) {
		case PlayMode::Editor:
			engineCore->RunEditorLoopIteration();
			thumbnailManager.CreateRequestedThumbnails();
			break;
		case PlayMode::Play:
			engineCore->RunLoopIteration();
			break;
		case PlayMode::Pause:
			break;
		}

		imguiEditor->Update();
		engineCore->UpdateWindows();

		if (newPlayMode != playMode) {
			TransferPlayMode(newPlayMode);
		}

		auto editorPluginManager = static_cast<Grindstone::Plugins::EditorPluginManager*>(engineCore->GetPluginManager());
		editorPluginManager->ProcessQueuedPluginInstallsAndUninstalls();
		GRIND_PROFILE_END_SESSION();

		auto index = engineCore->windowManager->GetWindowByIndex(0)->GetWindowGraphicsBinding()->GetCurrentSwapchainIndex();

		auto timestamps = &allTimestamps[((index + 2) % 3) * 32];
		engineCore->GetGraphicsCore()->GetTimestamps(timestamps, 16);

		float timestampPeriod = 10.0f;
		for (size_t i = 0; i < 8; ++i) {
			size_t t = i * 4;
			if (timestamps[t + 1] != 0 && timestamps[t + 3] != 0) {
				float elapsed = float(timestamps[t + 2] - timestamps[t]) / 1000000.0f;
				std::cout << elapsed << "ms\n";
			}
		}

	}
}

void Manager::SetPlayMode(PlayMode newPlayMode) {
	this->newPlayMode = newPlayMode;
}

void Manager::TransferPlayMode(PlayMode newPlayMode) {
	// Reset input before setting the new playMode
	engineCore->GetInputManager()->SetCursorIsRawMotion(false);
	engineCore->GetInputManager()->SetCursorMode(Input::CursorMode::Normal);

	Grindstone::WorldContextManager* worldContextManager = engineCore->GetWorldContextManager();
	Grindstone::ECS::ComponentRegistrar* componentRegistry = engineCore->GetComponentRegistrar();
	if (newPlayMode == PlayMode::Editor && playMode == PlayMode::Play) {
		worldContextManager->Remove(runtimeWorldContext);
		runtimeWorldContext = nullptr;
		worldContextManager->SetActiveWorldContextSet(editorWorldContext);
	}
	else if (newPlayMode == PlayMode::Play && playMode == PlayMode::Editor) {
		runtimeWorldContext = worldContextManager->Create("Play Mode");
		worldContextManager->SetActiveWorldContextSet(runtimeWorldContext);
		componentRegistry->CopyRegistry(*runtimeWorldContext, *editorWorldContext);
		componentRegistry->CallCreateOnRegistry(*runtimeWorldContext);
	}

	selection.Clear();

	playMode = newPlayMode;
}

PlayMode Manager::GetPlayMode() const {
	return playMode;
}

const std::filesystem::path& Manager::GetProjectPath() const {
	return projectPath;
}

const std::filesystem::path& Manager::GetCompiledAssetsPath() const {
	return compiledAssetsPath;
}

const std::filesystem::path& Grindstone::Editor::Manager::GetEngineBinariesPath() const {
	return engineBinariesPath;
}

bool Manager::OnKeyPress(Grindstone::Events::BaseEvent* ev) {
	const Events::KeyPressEvent* onKeyPressEvent = dynamic_cast<Events::KeyPressEvent*>(ev);

	if (onKeyPressEvent == nullptr) {
		return false;
	}

	switch (onKeyPressEvent->code) {
		case Events::KeyPressCode::Escape:
			if (GetPlayMode() != Editor::PlayMode::Editor) {
				SetPlayMode(Editor::PlayMode::Editor);
				return true;
			}
			break;
		default: ;
	}

	return false;
}

bool Manager::OnTryQuit(Grindstone::Events::BaseEvent* ev) {
	shouldClose = true;

	return false;
}

bool Manager::OnForceQuit(Grindstone::Events::BaseEvent* ev) {
	shouldClose = true;

	return true;
}

using CreateEngineFunction = Grindstone::EngineCore*();
bool Manager::LoadEngine() {
	engineCoreLibraryHandle = Grindstone::Utilities::Modules::Load("EngineCore");

	if (engineCoreLibraryHandle == nullptr) {
		std::cerr << "Failed to load EngineCore Module.\n";
		return false;
	}

	CreateEngineFunction* createEngineFn =
		static_cast<CreateEngineFunction*>(Utilities::Modules::GetFunction(engineCoreLibraryHandle, "CreateEngine"));
	if (createEngineFn == nullptr) {
		std::cerr << "Failed to load CreateEngine in EngineCore Module.\n";
		return false;
	}

	Grindstone::EngineCore::EarlyCreateInfo earlyCreateInfo;
	earlyCreateInfo.isEditor = true;
	earlyCreateInfo.applicationModuleName = "GrindstoneGameEditor";
	earlyCreateInfo.applicationTitle = "Grindstone Game Editor";
	const std::string projectPathAsStr = projectPath.string();
	earlyCreateInfo.projectPath = projectPathAsStr.c_str();
	const std::string currentPath = std::filesystem::current_path().string();
	earlyCreateInfo.engineBinaryPath = currentPath.c_str();

	engineCore = createEngineFn();

	if (engineCore == nullptr) {
		return false;
	}

	Grindstone::EngineCore::SetInstance(*engineCore);

	if (!engineCore->EarlyInitialize(earlyCreateInfo)) {
		return false;
	}

	Plugins::Interface* pluginInterface = engineCore->GetPluginInterface();
	Grindstone::Memory::AllocatorCore::SetAllocatorState(pluginInterface->GetAllocatorState());
	pluginInterface->SetEditorInterface(Grindstone::Memory::AllocatorCore::Allocate<Grindstone::Plugins::EditorPluginInterface>());
	Grindstone::Profiler::Manager::Set(pluginInterface->GetProfiler());
	Grindstone::HashedString::SetHashMap(pluginInterface->GetHashedStringMap());
	Grindstone::Logger::SetLoggerState(pluginInterface->GetLoggerState());
	Grindstone::CvarSystem::SetInstance(pluginInterface->GetCvarSystem());

	EngineCore::LateCreateInfo lateCreateInfo;
	assetLoader = lateCreateInfo.assetLoader = Grindstone::Memory::AllocatorCore::Allocate<Assets::FileAssetLoader>();
	Grindstone::Plugins::EditorPluginManager* pluginManager = Grindstone::Memory::AllocatorCore::Allocate<Grindstone::Plugins::EditorPluginManager>();
	lateCreateInfo.pluginManagerOverride = pluginManager;
	pluginManager->AddPluginsFolder(Grindstone::EngineCore::GetInstance().GetEngineBasePath() / "plugins");
	pluginManager->AddPluginsFolder(Grindstone::Editor::Manager::GetInstance().GetProjectPath() / "plugins");
	
	pluginManager->PreprocessPlugins();
	pluginManager->LoadPluginsByStage("EditorAfterEarlyInitialize");

	if (!engineCore->Initialize(lateCreateInfo)) {
		return false;
	}

	return true;
}

Manager::~Manager() {
	if (engineCore != nullptr) {
		if (engineCore->GetGraphicsCore() != nullptr) {
			engineCore->GetGraphicsCore()->WaitUntilIdle();
			engineCore->ForceDeleteAllDeferred();
		}

		Grindstone::Renderer::RenderingPipeline* renderingPipeline = engineCore->GetRenderingPipeline();
		if (renderingPipeline != nullptr) {
			renderingPipeline->UnregisterFeature<Editor::RendererFeatures::SelectionOutline>();
			renderingPipeline->UnregisterFeature<Editor::RendererFeatures::MousePick>();
			renderingPipeline->UnregisterFeature<Editor::RendererFeatures::Gizmos>();
			renderingPipeline->UnregisterFeature<Editor::RendererFeatures::Grid>();
		}

		Grindstone::Plugins::IPluginManager* pluginManager = engineCore->GetPluginManager();
		if (pluginManager != nullptr) {
			pluginManager->UnloadPluginsByStage("EditorAfterUiSetup");
			pluginManager->UnloadPluginsByStage("EditorAfterSceneInitialization");
			pluginManager->UnloadPluginsByStage("EditorBeforeSceneInitialization");
			pluginManager->UnloadPluginsByStage("EditorAfterCameraInitialization");
			pluginManager->UnloadPluginsByStage("EditorBeforeCameraInitialization");
			pluginManager->UnloadPluginsByStage("EditorAssetImportLate");
			pluginManager->UnloadPluginsByStage("EditorAssetImportEarly");
			pluginManager->UnloadPluginsByStage("EditorEarly");
		}
	}

	if (imguiEditor != nullptr) {
		AllocatorCore::Free(imguiEditor);
		imguiEditor = nullptr;
	}

	if (engineCore != nullptr) {
		engineCore->GetSceneManager()->CloseActiveScenes();

		Grindstone::WorldContextManager* cxtManager = engineCore->GetWorldContextManager();
		if (cxtManager) {
			if (runtimeWorldContext != nullptr) {
				cxtManager->Remove(runtimeWorldContext);
			}

			if (editorWorldContext != nullptr) {
				cxtManager->Remove(editorWorldContext);
			}
		}

		engineCore->GetPluginManager()->UnloadPluginsByStage("EditorAfterEarlyInitialize");

		Plugins::Interface* pluginInterface = engineCore->GetPluginInterface();
		Plugins::IEditorInterface* editorPluginInterface = pluginInterface->GetEditorInterface();
		Grindstone::Memory::AllocatorCore::Free(assetLoader);

		if (engineCoreLibraryHandle) {
			using DestroyEngineFunction = void *();

			DestroyEngineFunction* destroyEngineFn =
				static_cast<DestroyEngineFunction*>(Utilities::Modules::GetFunction(engineCoreLibraryHandle, "DestroyEngine"));
			if (destroyEngineFn != nullptr) {
				destroyEngineFn();
			}

			Grindstone::Utilities::Modules::Unload(engineCoreLibraryHandle);
			engineCoreLibraryHandle = nullptr;
		}

		Grindstone::Memory::AllocatorCore::Free(editorPluginInterface);
	}
}
