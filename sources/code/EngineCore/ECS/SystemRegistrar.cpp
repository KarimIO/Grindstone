#include <Common/Logger.hpp>
#include <Common/Profiling.hpp>

#include "SystemRegistrar.hpp"

using namespace Grindstone::ECS;

static bool CompareEntryOrder(const SystemRegistrar::Entry& a, const SystemRegistrar::Entry& b) {
	return a.priority < b.priority;
}

static SystemRegistrar::Entry* GetEntryFromArray(const char* name, std::vector<SystemRegistrar::Entry>& entries) {
	Grindstone::HashedString hashedName(name);
	for (SystemRegistrar::Entry& entry : entries) {
		if (entry.hashedName == hashedName) {
			return &entry;
		}
	}

	return nullptr;
}

SystemRegistrar::Entry* SystemRegistrar::GetEntry(const char* name) {
	return GetEntryFromArray(name, systemFactories);
}

SystemRegistrar::Entry* SystemRegistrar::GetEditorEntry(const char* name) {
	return GetEntryFromArray(name, editorSystemFactories);
}

void SystemRegistrar::RegisterSystem(const char* name, SystemFactory factory, int32_t priority) {
	if (GetEntry(name) != nullptr) {
		GPRINT_ERROR(LogSource::EngineCore, "Registering a system that has already been registered: {}", name);
		return;
	}
	
	SystemRegistrar::Entry entry{.name = name,
						   .hashedName = HashedString(name),
						   .callback = factory,
						   .priority = priority};

	auto it = std::lower_bound(systemFactories.begin(), systemFactories.end(), entry, CompareEntryOrder);
	systemFactories.insert(it, entry);
}

void SystemRegistrar::RegisterEditorSystem(const char* name, SystemFactory factory, int32_t priority) {
	if (GetEditorEntry(name) != nullptr) {
		GPRINT_ERROR(LogSource::EngineCore, "Registering an editor system that has already been registered: {}", name);
		return;
	}

	SystemRegistrar::Entry entry{.name = name,
								 .hashedName = HashedString(name),
								 .callback = factory,
								 .priority = priority};

	auto it = std::lower_bound(editorSystemFactories.begin(), editorSystemFactories.end(), entry, CompareEntryOrder);
	editorSystemFactories.insert(it, entry);
}

void SystemRegistrar::UnregisterSystem(const char* name) {
	auto sys = GetEditorEntry(name);
	if (sys == nullptr) {
		GPRINT_ERROR(LogSource::EngineCore, "Unregistering a system that isn't registered: {}", name);
		return;
	}

	systemFactories.erase(systemFactories.begin() + (sys - &systemFactories[0]));
}

void SystemRegistrar::UnregisterEditorSystem(const char* name) {
	auto sys = GetEditorEntry(name);
	if (sys == nullptr) {
		GPRINT_ERROR(LogSource::EngineCore, "Unregistering an editor system that isn't registered: {}", name);
		return;
	}
	
	editorSystemFactories.erase(editorSystemFactories.begin() + (sys - &editorSystemFactories[0]));
}

void SystemRegistrar::Update(Grindstone::WorldContextSet& worldContextSet) {
	GRIND_PROFILE_SCOPE("SystemRegistrar::Update");
	for (SystemRegistrar::Entry& systemFactory : systemFactories) {
		GRIND_PROFILE_SCOPE(systemFactory.name.c_str());
		systemFactory.callback(worldContextSet);
	}
}

void SystemRegistrar::EditorUpdate(
	Grindstone::WorldContextSet& worldContextSet) {
	GRIND_PROFILE_SCOPE("SystemRegistrar::EditorUpdate");
	for (SystemRegistrar::Entry& systemFactory : editorSystemFactories) {
		GRIND_PROFILE_SCOPE(systemFactory.name.c_str());
		systemFactory.callback(worldContextSet);
	}
}

SystemRegistrar::~SystemRegistrar() {
	systemFactories.clear();
	editorSystemFactories.clear();
}
