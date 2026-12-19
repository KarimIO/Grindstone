#pragma once

#include <Common/Graphics/Core.hpp>
#include <Common/Rendering/RenderGraphBuilder.hpp>
#include <Common/Rendering/RendererFeature.hpp>
#include <EngineCore/Assets/AssetReference.hpp>
#include <EngineCore/Assets/PipelineSet/ComputePipelineAsset.hpp>

namespace Grindstone::Renderer {
	class GroundTruthAmbientOcclusion : public Rendering::RendererFeature {
	public:
		GroundTruthAmbientOcclusion() : Rendering::RendererFeature("GroundTruthAmbientOcclusion", Rendering::DeferredRenderGraphOrderEvent::ScreenSpaceAmbientOcclusion) {}
		static const char* GetStaticFeatureName() { return "GroundTruthAmbientOcclusion"; }
		virtual void Initialize() override;
		virtual void Bind(
			Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
			Grindstone::Renderer::RenderFrameContext& context
		) override;
		virtual ~GroundTruthAmbientOcclusion() override;

		struct ImageSet {
			Grindstone::GraphicsAPI::Buffer* configurationBuffer = nullptr;
			Grindstone::GraphicsAPI::DescriptorSet* descriptorSet = nullptr;
		};

	private:
		void CreateDescriptorSets();
		void UpdateGroundTruthAmbientOcclusionUBO();
		void CreateGroundTruthAmbientOcclusionResources();
		void UpdateGroundTruthAmbientOcclusionDescriptorSet();
		void CreateUniformBuffers();

		Grindstone::AssetReference<Grindstone::ComputePipelineAsset> prefilterPipelineSet;
		Grindstone::AssetReference<Grindstone::ComputePipelineAsset> mainPipelineSet;
		Grindstone::AssetReference<Grindstone::ComputePipelineAsset> denoisePipelineSet;
		Grindstone::GraphicsAPI::SamplerRef screenSampler;

		Grindstone::GraphicsAPI::Buffer* configurationStagingBuffer = nullptr;
		Grindstone::GraphicsAPI::DescriptorSet* stagingDescriptorSet = nullptr;
		Grindstone::GraphicsAPI::DescriptorSetLayoutRef descriptorSetLayout;

		std::array<ImageSet, 3> imageSets;
	};
}
