#pragma once

#include <string>
#include <vector>

#include <alc.h>

#include "OneShotManager.hpp"
#include "Source.hpp"

namespace Grindstone::Audio {
	class Core {
	public:
		Core();
		~Core();

		static Audio::Core& GetInstance();
		virtual bool GetAvailableDevices(std::vector<std::string>& devicesVec, ALCdevice* device);
		Grindstone::Audio::OneShotManager& GetOneShotManager();

	private:
		ALCdevice* device = nullptr;
		ALCcontext* context = nullptr;
		static Core* instance;

		Grindstone::Audio::OneShotManager oneShotManager;
	};
}
