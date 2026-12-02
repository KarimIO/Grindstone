#include <Grindstone.Audio.OpenAL/include/OneShotManager.hpp>
#include <Assert.hpp>

constexpr size_t defaultOneShotCount = 32;

Grindstone::Audio::OneShotManager::OneShotManager() {
	oneShots.resize(defaultOneShotCount);
}

Grindstone::Audio::OneShotManager::OneShotHandle Grindstone::Audio::OneShotManager::CreateOneShot(
	AssetReference<AudioClipAsset> audioClip,
	Grindstone::Math::Float3 position,
	float volume,
	float pitch
) {
	for (size_t i = 0; oneShots.size(); ++i) {
		OneShot& os = oneShots[i];

		if (!os.audioClip.IsValid()) {
			Audio::Source::CreateInfo createInfo {
				.volume = volume,
				.pitch = pitch,
				.position = {position.x, position.y, position.z},
				.audioClip = audioClip.Get(),
				.isLooping = false
			};

			os.audioClip = audioClip;
			os.generation++;
			os.audioSource = std::move(Audio::Source(createInfo));

			os.audioSource.Play();

			return OneShotHandle{i, os.generation};
		}
	}

	GS_ASSERT_LOG("Unable to create a oneshot.");

	return OneShotHandle{0, 0};
}

bool Grindstone::Audio::OneShotManager::OneShotVolume(OneShotHandle handle, float volume) {
	auto& os = oneShots[handle.index];
	if (os.generation == handle.generation) {
		return false;
	}

	os.audioSource.SetVolume(volume);

	return true;
}

bool Grindstone::Audio::OneShotManager::OneShotPitch(OneShotHandle handle,  float pitch) {
	auto& os = oneShots[handle.index];
	if (os.generation == handle.generation) {
		return false;
	}

	os.audioSource.SetPitch(pitch);

	return true;
}

bool Grindstone::Audio::OneShotManager::OneShotMovePosition(OneShotHandle handle, Grindstone::Math::Float3 position) {
	auto& os = oneShots[handle.index];
	if (os.generation == handle.generation) {
		return false;
	}

	os.audioSource.SetPosition(position.x, position.y, position.z);

	return true;
}

bool Grindstone::Audio::OneShotManager::OneShotEnd(OneShotHandle handle) {
	auto& os = oneShots[handle.index];
	if (os.generation == handle.generation) {
		return false;
	}

	os.audioClip.Release();

	return true;
}

void Grindstone::Audio::OneShotManager::Update() {}

#include <Grindstone.Audio.OpenAL/include/Core.hpp>

extern "C" {
	AUDIO_OPENAL_API Grindstone::Audio::OneShotManager::OneShotHandle CreateOneShot(
		Grindstone::AssetReference<Grindstone::Audio::AudioClipAsset> audioClip,
		Grindstone::Math::Float3 position,
		float volume = 1.0f, float pitch = 1.0f
	) {
		Grindstone::Audio::Core& audioCore = Grindstone::Audio::Core::GetInstance();
		Grindstone::Audio::OneShotManager& oneShotManager = audioCore.GetOneShotManager();
		return oneShotManager.CreateOneShot(audioClip, position, volume, pitch);
	}

	AUDIO_OPENAL_API bool SetOneShotVolume(
		Grindstone::Audio::OneShotManager::OneShotHandle handle, float volume) {
		Grindstone::Audio::Core& audioCore = Grindstone::Audio::Core::GetInstance();
		Grindstone::Audio::OneShotManager& oneShotManager = audioCore.GetOneShotManager();
		return oneShotManager.OneShotVolume(handle, volume);
	}

	AUDIO_OPENAL_API bool SetOneShotPitch(
		Grindstone::Audio::OneShotManager::OneShotHandle handle, float pitch) {
		Grindstone::Audio::Core& audioCore = Grindstone::Audio::Core::GetInstance();
		Grindstone::Audio::OneShotManager& oneShotManager = audioCore.GetOneShotManager();
		return oneShotManager.OneShotPitch(handle, pitch);
	}

	AUDIO_OPENAL_API bool SetOneShotPosition(
		Grindstone::Audio::OneShotManager::OneShotHandle handle,
		Grindstone::Math::Float3 position) {
		Grindstone::Audio::Core& audioCore = Grindstone::Audio::Core::GetInstance();
		Grindstone::Audio::OneShotManager& oneShotManager = audioCore.GetOneShotManager();
		return oneShotManager.OneShotMovePosition(handle, position);
	}

	AUDIO_OPENAL_API bool EndOneShot(
		Grindstone::Audio::OneShotManager::OneShotHandle handle) {
		Grindstone::Audio::Core& audioCore = Grindstone::Audio::Core::GetInstance();
		Grindstone::Audio::OneShotManager& oneShotManager = audioCore.GetOneShotManager();
		return oneShotManager.OneShotEnd(handle);
	}
}
