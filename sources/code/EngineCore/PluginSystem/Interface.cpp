#include "Interface.hpp"
#include "Interface.hpp"

#include <Common/Console/Cvars.hpp>
#include <Common/Logger.hpp>
#include <Common/Rendering/RendererFeature.hpp>
#include <Common/Window/Window.hpp>
#include <Common/Profiling.hpp>
#include <EngineCore/AssetRenderer/AssetRendererManager.hpp>
#include <EngineCore/ECS/SystemRegistrar.hpp>
#include <EngineCore/EngineCore.hpp>
#include <EngineCore/Rendering/RenderingPipeline.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>
#include <EngineCore/WorldContext/WorldContextManager.hpp>

// TODO: Define this type.
#ifndef GS_RUNTIME
#include <Editor/AssetRegistry.hpp>
#endif

using namespace Grindstone;

void Plugins::Interface::SetEditorInterface(IEditorInterface* editorInterface) {
	this->editorInterface = editorInterface;
}

Plugins::IEditorInterface* Plugins::Interface::GetEditorInterface() const {
	return editorInterface;
}

EngineCore* Plugins::Interface::GetEngineCore() {
	return &EngineCore::GetInstance();
}

GraphicsAPI::Core* Plugins::Interface::GetGraphicsCore() {
	return EngineCore::GetInstance().GetGraphicsCore();
}

Grindstone::Logger::LoggerState* Plugins::Interface::GetLoggerState() const {
	return Grindstone::Logger::GetLoggerState();
}

Grindstone::Memory::AllocatorCore::AllocatorState* Plugins::Interface::GetAllocatorState() const {
	return Grindstone::Memory::AllocatorCore::GetAllocatorState();
}

Grindstone::CvarSystem* Grindstone::Plugins::Interface::GetCvarSystem() const {
	return Grindstone::CvarSystem::GetInstance();
}

void Plugins::Interface::RegisterWorldContextFactory(Grindstone::HashedString contextName, Grindstone::UniquePtr<Grindstone::WorldContext>(*factoryFn)()) {
	Grindstone::EngineCore::GetInstance().GetWorldContextManager()->Register(contextName, factoryFn);
}

void Plugins::Interface::UnregisterWorldContextFactory(Grindstone::HashedString contextName) {
	Grindstone::EngineCore::GetInstance().GetWorldContextManager()->Unregister(contextName);
}

void Plugins::Interface::RegisterRendererFeature(Grindstone::Rendering::RendererFeature* feature) {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	Grindstone::Renderer::RenderingPipeline* pipeline = engineCore.GetRenderingPipeline();
	pipeline->RegisterFeature(feature);
}

Grindstone::Rendering::RendererFeature* Plugins::Interface::UnregisterRendererFeature(const char* name) {
	Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
	Grindstone::Renderer::RenderingPipeline* pipeline = engineCore.GetRenderingPipeline();
	return pipeline->UnregisterFeature(name);
}

void Plugins::Interface::RegisterGraphicsCore(GraphicsAPI::Core* gw) {
	EngineCore::GetInstance().RegisterGraphicsCore(gw);
}

void Plugins::Interface::RegisterWindowManager(WindowManager* windowManager) {
	GetEngineCore()->windowManager = windowManager;
}

void Plugins::Interface::RegisterDisplayManager(DisplayManager* displayManager) {
	GetEngineCore()->displayManager = displayManager;
}

Grindstone::Profiler::Manager* Grindstone::Plugins::Interface::GetProfiler() const {
	return &Grindstone::Profiler::Manager::Get();
}

Grindstone::HashedString::HashMap* Grindstone::Plugins::Interface::GetHashedStringMap() const {
	return Grindstone::HashedString::GetHashedStringMap();
}

Window* Plugins::Interface::CreateDisplayWindow(Window::CreateInfo& ci) {
	if (windowFactoryFn) {
		return windowFactoryFn(ci);
	}

	return nullptr;
}

Display Plugins::Interface::GetMainDisplay() {
	if (!getMainDisplayFn) {
		return Display();
	}

	return getMainDisplayFn();
}

uint8_t Plugins::Interface::CountDisplays() {
	if (!countDisplaysFn) {
		return -1;
	}

	return countDisplaysFn();
}


void Plugins::Interface::EnumerateDisplays(Display* displays) {
	if (enumerateDisplaysFn) {
		enumerateDisplaysFn(displays);
	}
}

void Plugins::Interface::RegisterSystem(const char* name, ECS::SystemFactory factory, int32_t priority) {
	systemRegistrar->RegisterSystem(name, factory, priority);
}

void Plugins::Interface::RegisterEditorSystem(const char* name, ECS::SystemFactory factory, int32_t priority) {
	systemRegistrar->RegisterEditorSystem(name, factory, priority);
}

void Plugins::Interface::UnregisterSystem(const char* name) {
	systemRegistrar->UnregisterSystem(name);
}

void Plugins::Interface::UnregisterEditorSystem(const char* name) {
	systemRegistrar->UnregisterEditorSystem(name);
}

void Plugins::Interface::RegisterAssetRenderer(BaseAssetRenderer* assetRenderer) {
	Grindstone::EngineCore::GetInstance().assetRendererManager->AddAssetRenderer(assetRenderer);
}

void Plugins::Interface::UnregisterAssetRenderer(BaseAssetRenderer* assetRenderer) {
	Grindstone::EngineCore::GetInstance().assetRendererManager->RemoveAssetRenderer(assetRenderer);
}

void Plugins::Interface::RegisterAssetType(AssetType assetType, const char* typeName, AssetImporter* assetImporter) {
	Grindstone::EngineCore::GetInstance().assetManager->RegisterAssetType(assetType, typeName, assetImporter);
}

void Plugins::Interface::UnregisterAssetType(AssetType assetType) {
	Grindstone::EngineCore::GetInstance().assetManager->UnregisterAssetType(assetType);
}
