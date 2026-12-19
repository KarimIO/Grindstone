#pragma once

#include "../pch.hpp"

#include <cstdint>
#include <functional>

#include <Common/Display/Display.hpp>
#include <Common/Graphics/Core.hpp>
#include <Common/Logging.hpp>
#include <Common/ResourcePipeline/AssetType.hpp>
#include <Common/Window/Window.hpp>
#include <EngineCore/AssetRenderer/BaseAssetRenderer.hpp>
#include <EngineCore/Assets/AssetImporter.hpp>
#include <EngineCore/ECS/ComponentFunctions.hpp>
#include <EngineCore/ECS/ComponentRegistrar.hpp>
#include <EngineCore/ECS/SystemFactory.hpp>
#include <EngineCore/ECS/SystemRegistrar.hpp>
#include <Common/Logger.hpp>
#include <EngineCore/WorldContext/WorldContext.hpp>

namespace Grindstone {
	namespace Memory::AllocatorCore {
		struct AllocatorState;
	}

	namespace GraphicsAPI {
		class Core;
	}

	namespace ECS {
		class SystemRegistrar;
	}

	namespace Rendering {
		class RendererFeature;
	}

	class CvarSystem;
	class WindowManager;
	class DisplayManager;
	class BaseAssetRenderer;

	namespace Plugins {
		class Manager;

		class IEditorInterface {
		public:
			virtual ~IEditorInterface() {}
		};

		namespace Rendering {
			class RendererFeature;
		}

		class ENGINE_CORE_API Interface {
		public:
			virtual void SetEditorInterface(Grindstone::Plugins::IEditorInterface* editorInterface);
			virtual Grindstone::Plugins::IEditorInterface* GetEditorInterface() const;

			virtual EngineCore* GetEngineCore();
			virtual GraphicsAPI::Core* GetGraphicsCore();
			virtual void RegisterGraphicsCore(Grindstone::GraphicsAPI::Core* core);
			virtual void RegisterWindowManager(Grindstone::WindowManager*);
			virtual void RegisterDisplayManager(Grindstone::DisplayManager*);
			virtual Window* CreateDisplayWindow(Window::CreateInfo&);
			virtual Display GetMainDisplay();
			virtual uint8_t CountDisplays();
			virtual void EnumerateDisplays(Display* displays);
			virtual void RegisterSystem(const char* name, ECS::SystemFactory factory, int32_t priority = 500);
			virtual void RegisterEditorSystem(const char* name, ECS::SystemFactory factory, int32_t priority = 500);
			virtual void UnregisterSystem(const char* name);
			virtual void UnregisterEditorSystem(const char* name);
			virtual void RegisterAssetRenderer(BaseAssetRenderer* assetRenderer);
			virtual void UnregisterAssetRenderer(BaseAssetRenderer* assetRenderer);
			virtual void RegisterAssetType(AssetType assetType, const char* typeName, AssetImporter* assetImporter);
			virtual void UnregisterAssetType(AssetType assetType);
			virtual Grindstone::Profiler::Manager* GetProfiler() const;
			virtual Grindstone::HashedString::HashMap* GetHashedStringMap() const;
			virtual Grindstone::Logger::LoggerState* GetLoggerState() const;
			virtual Grindstone::Memory::AllocatorCore::AllocatorState* GetAllocatorState() const;
			virtual Grindstone::CvarSystem* GetCvarSystem() const;
			virtual void RegisterWorldContextFactory(Grindstone::HashedString contextName, Grindstone::UniquePtr<Grindstone::WorldContext> (*FactoryFn)());
			virtual void UnregisterWorldContextFactory(Grindstone::HashedString contextName);
			virtual void RegisterRendererFeature(Grindstone::Rendering::RendererFeature* feature);
			virtual Grindstone::Rendering::RendererFeature* UnregisterRendererFeature(const char* name);

			template<typename ClassType>
			void RegisterWorldContextFactory(Grindstone::HashedString contextName) {
				RegisterWorldContextFactory(contextName, Grindstone::WorldContext::Create<ClassType>);
			}

			template<typename ClassType>
			void RegisterComponent() {
				componentRegistrar->RegisterComponent<ClassType>();
			}

			template<typename T>
			void UnregisterComponent() {
				componentRegistrar->UnregisterComponent<T>();
			}

			template<typename ClassType>
			void RegisterRendererFeature() {
				RegisterRendererFeature(Grindstone::Memory::AllocatorCore::Allocate<ClassType>());
			}

			template<typename ClassType>
			void UnregisterRendererFeature() {
				Grindstone::Memory::AllocatorCore::Free<ClassType>(static_cast<ClassType*>(UnregisterRendererFeature(ClassType::GetStaticFeatureName())));
			}

			template<typename Asset>
			void RegisterAssetType(AssetImporter* assetImporter) {
				RegisterAssetType(Asset::GetStaticType(), Asset::GetStaticTypeName().c_str(), assetImporter);
			}

			template<typename Asset>
			void UnregisterAssetType() {
				UnregisterAssetType(Asset::GetStaticType());
			}

			ECS::ComponentRegistrar* componentRegistrar = nullptr;
			ECS::SystemRegistrar* systemRegistrar = nullptr;
		private:
			Grindstone::Plugins::IEditorInterface* editorInterface = nullptr;
			Grindstone::Window* (*windowFactoryFn)(Grindstone::Window::CreateInfo&) = nullptr;
			Grindstone::Display(*getMainDisplayFn)() = nullptr;
			uint8_t (*countDisplaysFn)() = nullptr;
			void    (*enumerateDisplaysFn)(Grindstone::Display*) = nullptr;
		};
	}
}
