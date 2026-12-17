#pragma once

#include <Common/Graphics/Core.hpp>
#include <Common/Rendering/RendererFeature.hpp>
#include <Common/Rendering/RenderGraphBuilder.hpp>
#include <EngineCore/Assets/AssetReference.hpp>
#include <EngineCore/Assets/PipelineSet/ComputePipelineAsset.hpp>

namespace Grindstone::Renderer {
	class ScreenSpaceReflections : public Rendering::RendererFeature {
	public:
		ScreenSpaceReflections() : Rendering::RendererFeature("ScreenSpaceReflections", Rendering::DeferredRenderGraphOrderEvent::SpecularSSR) {}
		static const char* GetStaticFeatureName() { return "ScreenSpaceReflections"; }
		virtual void Initialize() override;
		virtual void Bind(
			Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
			Grindstone::Renderer::RenderFrameContext& context
		) override;
		virtual ~ScreenSpaceReflections() override;

	private:
		bool FindEnvironmentMap(
			const entt::registry& registry,
			const Grindstone::AssetReference<Grindstone::TextureAsset> brdfLut,
			Grindstone::GraphicsAPI::DescriptorSet* reflectionDescriptorSet,
			Grindstone::GraphicsAPI::ImageView*& currentEnvironmentMapImageView
		);

		Grindstone::AssetReference<Grindstone::ComputePipelineAsset> ssrPipelineSet;
		Grindstone::GraphicsAPI::SamplerRef screenSampler;

		Grindstone::AssetReference<Grindstone::TextureAsset> brdfLut;
		Grindstone::GraphicsAPI::ImageView* currentEnvironmentMapImageView = nullptr;
		Grindstone::GraphicsAPI::DescriptorSetLayoutRef reflectionDescriptorSetLayout;
		Grindstone::GraphicsAPI::DescriptorSet* reflectionDescriptorSet = nullptr;
	};
}
