#pragma once

#include <Common/Graphics/Sampler.hpp>
#include <EngineCore/Assets/Asset.hpp>

namespace Grindstone {
	namespace GraphicsAPI {
		class Image;
		class ImageView;
		class Sampler;
	}

	struct TextureAsset : public Asset {
		TextureAsset(Uuid uuid) : Asset(uuid, uuid.ToString()) {}
		GraphicsAPI::Image* image = nullptr;
		GraphicsAPI::ImageView* imageView = nullptr;
		GraphicsAPI::SamplerRef defaultSampler;

		DEFINE_ASSET_TYPE("Texture", AssetType::Texture)
	};
}
