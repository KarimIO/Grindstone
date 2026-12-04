#include <imgui.h>
#include <entt/entt.hpp>
#include "SystemPanel.hpp"
#include "EngineCore/ECS/SystemRegistrar.hpp"

namespace Grindstone::Editor::ImguiEditor {
	SystemPanel::SystemPanel(ECS::SystemRegistrar* systemRegistrar) {
		this->systemRegistrar = systemRegistrar;
	}
			
	void SystemPanel::Render() {
		if (isShowingPanel) {
			ImGui::Begin("Systems", &isShowingPanel);

			for (auto& system : systemRegistrar->systemFactories) {
				RenderSystem(system.name.c_str());
			}

			ImGui::End();
		}
	}

	void SystemPanel::RenderSystem(const char *system) {
		ImGui::Text(system);
	}
}
