#pragma once

#include <entt/entt.hpp>
#include <string>
#include <unordered_map>

#include "SystemFactory.hpp"
using namespace Grindstone;

namespace Grindstone {
	namespace ECS {
		class SystemRegistrar {
		public:
			struct Entry {
				std::string name;
				Grindstone::HashedString hashedName;
				SystemFactory callback;
				int32_t priority; 
			};

			SystemRegistrar() = default;
			virtual void RegisterSystem(const char* name, SystemFactory factory, int32_t priority = 5000);
			virtual void RegisterEditorSystem(const char* name, SystemFactory factory, int32_t priority = 5000);
			virtual void UnregisterSystem(const char* name);
			virtual void UnregisterEditorSystem(const char* name);
			void Update(Grindstone::WorldContextSet& worldContextSet);
			void EditorUpdate(Grindstone::WorldContextSet& worldContextSet);
			~SystemRegistrar();
			Entry* GetEntry(const char* name);
			Entry* GetEditorEntry(const char* name);
			std::vector<Entry> systemFactories;
			std::vector<Entry> editorSystemFactories;
		private:
		};
	}
}
