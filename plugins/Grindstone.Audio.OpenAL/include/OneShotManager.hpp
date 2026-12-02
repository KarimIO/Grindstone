#pragma once

#include <Common/Math.hpp>
#include <EngineCore/Assets/AssetReference.hpp>

#include "Source.hpp"

namespace Grindstone::Audio {
	class OneShotManager {
	public:
		struct OneShot {
			size_t generation = 0;
			AssetReference<AudioClipAsset> audioClip;
			Grindstone::Audio::Source audioSource;
		};

		struct OneShotHandle {
			size_t index = 0;
			size_t generation = 0;
		};

		OneShotManager();
		OneShotHandle CreateOneShot(AssetReference<AudioClipAsset> audioClip, Grindstone::Math::Float3 position, float volume = 1.0f, float pitch = 1.0f);
		bool OneShotVolume(OneShotHandle handle, float volume);
		bool OneShotPitch(OneShotHandle handle, float pitch);
		bool OneShotMovePosition(OneShotHandle handle, Grindstone::Math::Float3 position);
		bool OneShotEnd(OneShotHandle handle);

		// Clean old sounds, update moved sounds.
		void Update();

		std::vector<OneShot> oneShots;
	};
}
