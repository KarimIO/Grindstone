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

		struct ImageSet {
			// Grindstone::GraphicsAPI::DescriptorSet* descriptorSets{};
			// std::array<Grindstone::GraphicsAPI::Buffer*, BLOOM_STAGE_COUNT> gtaoStageBuffers{};
			// Grindstone::GraphicsAPI::Buffer* gtaoDataBuffer{};
			// Grindstone::Math::Uint2 size;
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

		std::array<ImageSet, 3> imageSets;
	};
}
