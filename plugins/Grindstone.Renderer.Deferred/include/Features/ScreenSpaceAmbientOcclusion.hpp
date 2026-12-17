#pragma once

#include <Common/Rendering/RendererFeature.hpp>
#include <Common/Rendering/RenderGraphBuilder.hpp>
#include <EngineCore/Assets/AssetReference.hpp>
#include <EngineCore/Assets/PipelineSet/GraphicsPipelineAsset.hpp>

namespace Grindstone::GraphicsAPI {
	class Buffer;
	class Image;
	class Sampler;
	class DescriptorSet;
	class DescriptorSetLayout;
}
namespace Grindstone::Renderer {
	class ScreenSpaceAmbientOcclusion : public Rendering::RendererFeature {
	public:
		ScreenSpaceAmbientOcclusion() : Rendering::RendererFeature("ScreenSpaceAmbientOcclusion", Rendering::DeferredRenderGraphOrderEvent::ScreenSpaceAmbientOcclusion) {}
		static const char* GetStaticFeatureName() { return "ScreenSpaceAmbientOcclusion"; }
		virtual void Initialize() override;
		virtual void Bind(
			Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
			Grindstone::Renderer::RenderFrameContext& context
		) override;
		virtual ~ScreenSpaceAmbientOcclusion() override;

	private:
		Grindstone::AssetReference<Grindstone::GraphicsPipelineAsset> ssaoPipelineSet;
		void CreateSsaoKernelAndNoise();

		Grindstone::GraphicsAPI::Buffer* ssaoUniformBuffer = nullptr;
		Grindstone::GraphicsAPI::Image* ssaoNoiseTexture = nullptr;
		Grindstone::GraphicsAPI::ImageView* ssaoNoiseTextureView = nullptr;
		Grindstone::GraphicsAPI::SamplerRef screenSampler;
		Grindstone::GraphicsAPI::SamplerRef ssaoNoiseSampler;
		Grindstone::GraphicsAPI::DescriptorSetLayoutRef ssaoInputDescriptorSetLayout;
		Grindstone::GraphicsAPI::DescriptorSet* ssaoInputDescriptorSet = nullptr;
	};
}
