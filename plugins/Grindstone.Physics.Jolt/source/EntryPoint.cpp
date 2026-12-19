#include <Grindstone.Physics.Jolt/include/pch.hpp>
#include <chrono>
#include <string>

#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/Memory.h>
#include <Jolt/RegisterTypes.h>

#include <EngineCore/PluginSystem/Interface.hpp>
#include <EngineCore/Utils/MemoryAllocator.hpp>
#include <EngineCore/EngineCore.hpp>
#include <EngineCore/ECS/SystemRegistrar.hpp>
#include <EngineCore/CoreComponents/Transform/TransformComponent.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include <Editor/PluginSystem/EditorPluginInterface.hpp>

#include <Grindstone.Physics.Jolt/include/Components/CharacterRigidbodyControllerComponent.hpp>
#include <Grindstone.Physics.Jolt/include/Components/ColliderComponent.hpp>
#include <Grindstone.Physics.Jolt/include/Components/RigidBodyComponent.hpp>
#include <Grindstone.Physics.Jolt/include/PhysicsSystem.hpp>
#include <Grindstone.Physics.Jolt/include/PhysicsWorldContext.hpp>

#include <imgui.h>

using namespace Grindstone::Memory;
using namespace Grindstone::Physics;

class JoltPhysicsSettingsPage : public Grindstone::Editor::ImguiEditor::Settings::BasePage {
	virtual void Open() {

	}

	virtual void Render() {
		ImGui::Text("Jolt Physics is here!");
	}
};

// Callback for traces, connect this to your own trace function if you have one
static void TraceImpl(const char* inFMT, ...) {
	// Format the message
	va_list list;
	va_start(list, inFMT);
	char buffer[1024];
	vsnprintf(buffer, sizeof(buffer), inFMT, list);
	va_end(list);

	GPRINT_TRACE(Grindstone::LogSource::Physics, buffer);
}

#ifdef JPH_ENABLE_ASSERTS

static bool AssertFailedImpl(const char* inExpression, const char* inMessage, const char* inFile, uint32_t inLine) {
	if (inMessage == nullptr) {
		Grindstone::Logger::Print(Grindstone::LogSeverity::Error, Grindstone::LogSource::Physics, 0, inFile, inLine, "{}", inExpression);
	}
	else {
		Grindstone::Logger::Print(Grindstone::LogSeverity::Error, Grindstone::LogSource::Physics, 0, inFile, inLine, "({}) {}", inExpression, inMessage);
	}
	return true;
};

#endif // JPH_ENABLE_ASSERTS

using namespace Grindstone::Memory::AllocatorCore;
static void* JoltPhysAllocate(size_t inSize) {
	constexpr size_t defaultAlignment = JPH_VECTOR_ALIGNMENT;
	return AllocatorCore::AllocateRaw(inSize, defaultAlignment, "Jolt Allocation");
}
static void* JoltPhysReallocate(void* inBlock, size_t inOldSize, size_t inNewSize) {
	constexpr size_t defaultAlignment = JPH_VECTOR_ALIGNMENT;
	return AllocatorCore::GetAllocatorState()->dynamicAllocator.ReallocRaw(inBlock, inNewSize, defaultAlignment, "Jolt Reallocation");
}
static void JoltPhysFree(void* inBlock) { AllocatorCore::Free(inBlock); }
static void* JoltPhysAlignedAllocate(size_t inSize, size_t inAlignment) { return AllocatorCore::AllocateRaw(inSize, inAlignment, "Jolt Allocation"); }
static void JoltPhysAlignedFree(void* inBlock) { AllocatorCore::Free(inBlock); }

extern "C" {
	JOLT_PHYSICS_EXPORT void InitializeModule(Plugins::Interface* pluginInterface) {
		Grindstone::HashedString::SetHashMap(pluginInterface->GetHashedStringMap());
		Grindstone::Logger::SetLoggerState(pluginInterface->GetLoggerState());
		Grindstone::Memory::AllocatorCore::SetAllocatorState(pluginInterface->GetAllocatorState());
		EngineCore::SetInstance(*pluginInterface->GetEngineCore());

		JPH::Allocate = JoltPhysAllocate;
		JPH::Reallocate = JoltPhysReallocate;
		JPH::Free = JoltPhysFree;
		JPH::AlignedAllocate = JoltPhysAlignedAllocate;
		JPH::AlignedFree = JoltPhysAlignedFree;

		// Install trace and assert callbacks
		JPH::Trace = TraceImpl;
		JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = AssertFailedImpl;)

		JPH::Factory::sInstance = Memory::AllocatorCore::Allocate<JPH::Factory>();
		JPH::RegisterTypes();

		pluginInterface->RegisterComponent<BoxColliderComponent>();
		pluginInterface->RegisterComponent<SphereColliderComponent>();
		pluginInterface->RegisterComponent<PlaneColliderComponent>();
		pluginInterface->RegisterComponent<CapsuleColliderComponent>();

		pluginInterface->RegisterWorldContextFactory<Grindstone::Physics::WorldContext>(physicsWorldContextName);
		pluginInterface->RegisterComponent<RigidBodyComponent>();
		pluginInterface->RegisterComponent<CharacterRigidbodyControllerComponent>();

		pluginInterface->RegisterSystem("PhysicsSystem", PhysicsJoltSystem);
	}

	JOLT_PHYSICS_EXPORT void ReleaseModule(Plugins::Interface* pluginInterface) {
		pluginInterface->UnregisterSystem("PhysicsSystem");

		pluginInterface->UnregisterComponent<CharacterRigidbodyControllerComponent>();
		pluginInterface->UnregisterComponent<RigidBodyComponent>();
		pluginInterface->UnregisterWorldContextFactory(physicsWorldContextName);

		pluginInterface->UnregisterComponent<CapsuleColliderComponent>();
		pluginInterface->UnregisterComponent<PlaneColliderComponent>();
		pluginInterface->UnregisterComponent<SphereColliderComponent>();
		pluginInterface->UnregisterComponent<BoxColliderComponent>();

		JPH::UnregisterTypes();
		Memory::AllocatorCore::Free(JPH::Factory::sInstance);
	}
}
