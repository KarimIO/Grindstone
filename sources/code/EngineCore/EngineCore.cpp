#include "EngineCore.hpp"
#include "pch.hpp"

#include <Common/Console/Cvars.hpp>
#include <Common/Event/WindowEvent.hpp>
#include <Common/Graphics/Core.hpp>
#include <Common/Window/WindowManager.hpp>
#include <EngineCore/AssetRenderer/AssetRendererManager.hpp>
#include <EngineCore/Assets/AssetManager.hpp>
#include <EngineCore/CoreComponents/setupCoreComponents.hpp>
#include <EngineCore/CoreSystems/setupCoreSystems.hpp>
#include <EngineCore/ECS/ComponentRegistrar.hpp>
#include <EngineCore/ECS/SystemRegistrar.hpp>
#include <EngineCore/Events/Dispatcher.hpp>
#include <EngineCore/Events/InputManager.hpp>
#include <EngineCore/PluginSystem/DefaultPluginManager.hpp>
#include <EngineCore/Rendering/RenderGraphContextSet.hpp>
#include <EngineCore/Rendering/RenderPassRegistry.hpp>
#include <EngineCore/Rendering/RenderingPipeline.hpp>
#include <EngineCore/Scenes/Manager.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>
#include <EngineCore/WorldContext/WorldContextManager.hpp>

#include "Logger.hpp"
#include "Profiling.hpp"

using namespace Grindstone;
using namespace Grindstone::Memory;

static Grindstone::EngineCore* engineCoreInstance = nullptr;

bool EngineCore::EarlyInitialize(EarlyCreateInfo& createInfo) {
	isEditor = createInfo.isEditor;
	projectPath = createInfo.projectPath;
	engineBinaryPath = createInfo.engineBinaryPath;
	engineBasePath = engineBinaryPath.parent_path().parent_path();
	binaryPath = projectPath / "bin";

	const size_t megabytesInGig = 1024u;
	if (!AllocatorCore::Initialize(megabytesInGig * 2u)) {
		return false;
	}

	Grindstone::HashedString::HashMap* hashMap = AllocatorCore::Allocate<Grindstone::HashedString::HashMap>();
	Grindstone::HashedString::SetHashMap(hashMap);
	eventDispatcher = AllocatorCore::Allocate<Events::Dispatcher>();
	Grindstone::CvarSystem* cvarSystem = Grindstone::CreateCvarSystemInstance();
	cvarSystem->CreateFloatCvar("test.cvar", "This is a test of the cvar system.", 0.0, 2.0, Grindstone::CvarFlags::EditorNumberSlider);

	firstFrameTime = std::chrono::steady_clock::now();

	Profiler::Manager::Set(AllocatorCore::Allocate<Profiler::Manager>());
	systemRegistrar = AllocatorCore::Allocate<ECS::SystemRegistrar>();
	componentRegistrar = AllocatorCore::Allocate<ECS::ComponentRegistrar>();

	pluginInterface = AllocatorCore::Allocate<Plugins::Interface>();
	pluginInterface->componentRegistrar = componentRegistrar;
	pluginInterface->systemRegistrar = systemRegistrar;

	Logger::Initialize(projectPath / "log" / "output.log", eventDispatcher);
	GRIND_PROFILE_BEGIN_SESSION("Grindstone Loading", projectPath / "log" / "grind-profile-load.json");
	GPRINT_INFO(LogSource::EngineCore, "Initializing {0}...", createInfo.applicationTitle);

	return true;
}

bool EngineCore::Initialize(LateCreateInfo& createInfo) {
	{
		GRIND_PROFILE_SCOPE("Setup Core Systems");
		SetupCoreSystems(systemRegistrar);
	}

	{
		GRIND_PROFILE_SCOPE("Setup Core Components");
		SetupCoreComponents(componentRegistrar);
	}

	// Load core (Logging, ECS and Plugin Manager)
	if (createInfo.pluginManagerOverride == nullptr) {
		pluginManager = AllocatorCore::Allocate<Plugins::DefaultPluginManager>();
		pluginManager->PreprocessPlugins();
	}
	else {
		pluginManager = createInfo.pluginManagerOverride;
	}

	Grindstone::Window* mainWindow = nullptr;
	{
		GRIND_PROFILE_SCOPE("Initialize Graphics Core");
		pluginManager->LoadPluginsByStage("EngineSystemsSetup");

		{
			GRIND_PROFILE_SCOPE("Set up InputManager and Window");
			inputManager =
				AllocatorCore::Allocate<Input::Manager>(eventDispatcher);

			Window::CreateInfo windowCreationInfo;
			windowCreationInfo.fullscreen = Window::FullscreenMode::Windowed;
			windowCreationInfo.title = "Sandbox";
			windowCreationInfo.width = 800;
			windowCreationInfo.height = 600;
			windowCreationInfo.engineCore = this;
			windowCreationInfo.isSwapchainControlledByEngine = !isEditor;
			mainWindow = windowManager->Create(windowCreationInfo);
			eventDispatcher->AddEventListener(
				Grindstone::Events::EventType::WindowTryQuit,
				std::bind(&EngineCore::OnTryQuit, this, std::placeholders::_1));
			eventDispatcher->AddEventListener(
				Grindstone::Events::EventType::WindowForceQuit,
				std::bind(&EngineCore::OnForceQuit, this,
						  std::placeholders::_1));
		}


		GraphicsAPI::Core::CreateInfo graphicsCoreInfo{mainWindow, true};
		if (!graphicsCore->Initialize(graphicsCoreInfo)) {
			return false;
		}
	}

	{
		GRIND_PROFILE_SCOPE("Create Renderer");
		renderpassRegistry =
			AllocatorCore::Allocate<Grindstone::RenderPassRegistry>();
	}

	GS_ASSERT_ENGINE(windowManager != nullptr);
	GS_ASSERT_ENGINE(graphicsCore != nullptr);
	renderingPipeline = AllocatorCore::Allocate<Renderer::RenderingPipeline>();

	worldContextManager = AllocatorCore::Allocate<Grindstone::WorldContextManager>();

	if (!isEditor) {
		Grindstone::WorldContextSet* worldContext = worldContextManager->Create("Runtime");
		worldContextManager->SetActiveWorldContextSet(worldContext);
	}

	pluginInterface->RegisterWorldContextFactory<Grindstone::Rendering::RenderGraphWorldContext>(Rendering::renderGraphWorldContextName);

	{
		inputManager->SetMainWindow(mainWindow);
	}

	const uint32_t poolSize = 2048;
	deferredDeletionQueue.Initialize(mainWindow->GetWindowGraphicsBinding()->GetMaxFramesInFlight(), poolSize);

	{
		GRIND_PROFILE_SCOPE("Initialize Asset Managers");
		assetManager = AllocatorCore::Allocate<Assets::AssetManager>(createInfo.assetLoader);
		assetRendererManager = AllocatorCore::Allocate<AssetRendererManager>();
	}


	sceneManager = AllocatorCore::Allocate<SceneManagement::SceneManager>();

	GPRINT_INFO(LogSource::EngineCore, "Application Initialized.");
	GRIND_PROFILE_END_SESSION();

	pluginManager->LoadPluginsByStage("EarlyEngineSetup");

	pluginManager->LoadPluginsByStage("JustBeforeEndOfEngineSetup");
	pluginManager->LoadPluginsByStage("EndOfEngineSetup");

	lastFrameTime = std::chrono::steady_clock::now();

	return true;
}

void EngineCore::PushDeletion(std::function<void()> fn) {
	deferredDeletionQueue.PushDeletion(fn);
}

void EngineCore::ForceDeleteAllDeferred() {
	deferredDeletionQueue.DeleteAll();
}

void EngineCore::InitializeScene(bool shouldLoadSceneFromDefaults, const char* scenePath) {
	GRIND_PROFILE_SCOPE("Loading Default Scene");

	Grindstone::Uuid uuid;
	if (shouldLoadSceneFromDefaults) {
		sceneManager->LoadDefaultScene();
	}
	else if (strcmp(scenePath, "") == 0) {
		sceneManager->CreateEmptyScene("Untitled");
	}
	else if (!Grindstone::Uuid::MakeFromString(scenePath, uuid)) {
		sceneManager->CreateEmptyScene("Untitled");
	}
	else {
		sceneManager->LoadScene(uuid);
	}
}

void EngineCore::ShowMainWindow() {
	windowManager->GetWindowByIndex(0)->Show();
}

void EngineCore::Run() {
	while (!shouldClose) {
		GRIND_PROFILE_BEGIN_SESSION("Grindstone Running", projectPath / "log/grind-profile-run.json");
		RunLoopIteration();
		UpdateWindows();
		GRIND_PROFILE_END_SESSION();
	}
}

void EngineCore::RunEditorLoopIteration() {
	GraphicsAPI::WindowGraphicsBinding* windowGraphicsBinding = windowManager->GetWindowByIndex(0)->GetWindowGraphicsBinding();
	{
		GRIND_PROFILE_SCOPE("WaitForRenderingFence");
		windowGraphicsBinding->WaitForRenderingFence();
	}

	{
		GRIND_PROFILE_SCOPE("DeferredDeletionQueue");
		deferredDeletionQueue.SetCurrentImageIndex(windowGraphicsBinding->GetCurrentImageIndex());
		deferredDeletionQueue.DeleteForFrame();
	}

	assetManager->ReloadQueuedAssets();
	CalculateDeltaTime();
	systemRegistrar->EditorUpdate(*worldContextManager->GetActiveWorldContextSet());
}

void EngineCore::RunLoopIteration() {
	GraphicsAPI::WindowGraphicsBinding* windowGraphicsBinding = windowManager->GetWindowByIndex(0)->GetWindowGraphicsBinding();
	{
		GRIND_PROFILE_SCOPE("WaitForRenderingFence");
		windowGraphicsBinding->WaitForRenderingFence();
	}

	{
		GRIND_PROFILE_SCOPE("DeferredDeletionQueue");
		deferredDeletionQueue.SetCurrentImageIndex(
			windowGraphicsBinding->GetCurrentImageIndex());
		deferredDeletionQueue.DeleteForFrame();
	}

	CalculateDeltaTime();
	systemRegistrar->Update(*worldContextManager->GetActiveWorldContextSet());
}

void EngineCore::UpdateWindows() {
	windowManager->UpdateWindows();
	eventDispatcher->HandleEvents();
}

EngineCore::~EngineCore() {
	GPRINT_INFO(LogSource::EngineCore, "Closing...");

	if (graphicsCore != nullptr) {
		graphicsCore->WaitUntilIdle();
	}

	deferredDeletionQueue.DeleteAll();

	if (windowManager != nullptr) {
		for (unsigned int i = 0; i < windowManager->GetNumWindows(); ++i) {
			windowManager->GetWindowByIndex(i)->Hide();
		}
	}

	if (sceneManager != nullptr) {
		sceneManager->CloseActiveScenes();
	}

	if (worldContextManager != nullptr) {
		pluginInterface->UnregisterWorldContextFactory(Rendering::renderGraphWorldContextName);
		worldContextManager->ClearContextSets();
	}

	if (pluginManager != nullptr) {
		pluginManager->UnloadPluginsByStage("EndOfEngineSetup");
		pluginManager->UnloadPluginsByStage("JustBeforeEndOfEngineSetup");
	}

	if (renderingPipeline != nullptr) {
		AllocatorCore::Free(renderingPipeline);
	}

	AllocatorCore::Free(worldContextManager);
	AllocatorCore::Free(renderpassRegistry);
	AllocatorCore::Free(sceneManager);
	AllocatorCore::Free(assetRendererManager);
	AllocatorCore::Free(assetManager);
	AllocatorCore::Free(inputManager);

	deferredDeletionQueue.DeleteAll();

	if (pluginManager) {
		pluginManager->UnloadPluginsByStage("EarlyEngineSetup");
		pluginManager->UnloadPluginsByStage("EngineSystemsSetup");
		AllocatorCore::Free(pluginManager);
	}

	AllocatorCore::Free(pluginInterface);

	AllocatorCore::Free(componentRegistrar);
	AllocatorCore::Free(systemRegistrar);
	AllocatorCore::Free(&Profiler::Manager::Get());
	Logger::GetLoggerState()->dispatcher = nullptr;
	AllocatorCore::Free(eventDispatcher);
	AllocatorCore::Free(Grindstone::CvarSystem::GetInstance());
	AllocatorCore::Free(Grindstone::HashedString::GetHashedStringMap());

	if (!AllocatorCore::IsEmpty()) {
		GPRINT_ERROR(LogSource::EngineCore, "Uncleared memory: {0} bytes left!", static_cast<intmax_t>(AllocatorCore::GetUsed()));
	}

	GPRINT_INFO(LogSource::EngineCore, "Closed.");
	AllocatorCore::CloseAllocator();
	Logger::CloseLogger();
}

void EngineCore::RegisterGraphicsCore(GraphicsAPI::Core* newGraphicsCore) {
	graphicsCore = newGraphicsCore;
}

void EngineCore::RegisterInputManager(Input::Interface* newInputManager) {
	inputManager = newInputManager;
}

Input::Interface* EngineCore::GetInputManager() const {
	return inputManager;
}

SceneManagement::SceneManager* EngineCore::GetSceneManager() const {
	return sceneManager;
}

Plugins::IPluginManager* EngineCore::GetPluginManager() const {
	return pluginManager;
}

Plugins::Interface* Grindstone::EngineCore::GetPluginInterface() const {
	return pluginInterface;
}

ECS::ComponentRegistrar* EngineCore::GetComponentRegistrar() const {
	return componentRegistrar;
}

GraphicsAPI::Core* EngineCore::GetGraphicsCore() const {
	return graphicsCore;
}

ECS::SystemRegistrar* EngineCore::GetSystemRegistrar() const {
	return systemRegistrar;
}

Events::Dispatcher* EngineCore::GetEventDispatcher() const {
	return eventDispatcher;
}

RenderPassRegistry* EngineCore::GetRenderPassRegistry() const {
	return renderpassRegistry;
}

WorldContextManager* EngineCore::GetWorldContextManager() const {
	return worldContextManager;
}

std::filesystem::path EngineCore::GetProjectPath() const {
	return projectPath;
}

std::filesystem::path EngineCore::GetBinaryPath() const {
	return binaryPath;
}

std::filesystem::path EngineCore::GetEngineBasePath() const {
	return engineBasePath;
}

std::filesystem::path EngineCore::GetEngineBinaryPath() const {
	return engineBinaryPath;
}

Profiler::Manager* EngineCore::GetProfiler() const {
	return &Profiler::Manager::Get();
}

bool EngineCore::OnTryQuit(Grindstone::Events::BaseEvent* ev) {
	shouldClose = true;
	return false;
}

bool EngineCore::OnForceQuit(Grindstone::Events::BaseEvent* ev) {
	shouldClose = true;
	return false;
}

entt::registry& EngineCore::GetEntityRegistry() {
	return worldContextManager->GetActiveWorldContextSet()->GetEntityRegistry();
}

Renderer::RenderingPipeline* EngineCore::GetRenderingPipeline() const {
	return renderingPipeline;
}

DeferredDeletionQueue& EngineCore::GetDeferredDeletionQueue() {
	return deferredDeletionQueue;
}

void EngineCore::CalculateDeltaTime() {
	GRIND_PROFILE_FUNC();
	const auto now = std::chrono::steady_clock::now();

	const auto elapsedTimeSinceLastFrame = now - lastFrameTime;
	const auto elapsedNsSinceLastFrame = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsedTimeSinceLastFrame).count();
	deltaTime = static_cast<double>(elapsedNsSinceLastFrame) * 0.000000001;

	const auto elapsedTimeSinceFirstTime = now - firstFrameTime;
	const auto elapsedNsSinceFirstTime = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsedTimeSinceFirstTime).count();
	currentTime = static_cast<double>(elapsedNsSinceFirstTime) * 0.000000001;

	lastFrameTime = now;
}

double EngineCore::GetTimeSinceLaunch() const {
	return currentTime;
}

double EngineCore::GetDeltaTime() const {
	return deltaTime;
}

extern "C" {
	ENGINE_CORE_API double TimeGetTimeSinceLaunch() {
		return EngineCore::GetInstance().GetTimeSinceLaunch();
	}

	ENGINE_CORE_API double TimeGetDeltaTime() {
		return EngineCore::GetInstance().GetDeltaTime();
	}
}
