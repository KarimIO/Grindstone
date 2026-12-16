#pragma once

#include <Common/Rendering/RendererFeature.hpp>
#include <Common/Rendering/RenderGraph.hpp>
#include <EngineCore/Assets/AssetReference.hpp>
#include <EngineCore/Assets/PipelineSet/GraphicsPipelineAsset.hpp>

namespace Grindstone::Renderer {
	class Sky : public Rendering::RendererFeature {
	public:
		Sky() : Rendering::RendererFeature("Sky", Rendering::DeferredRenderGraphOrderEvent::Skybox) {}
		static const char* GetStaticFeatureName() { return "Sky"; }
		virtual void Bind(
			Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
			Grindstone::Renderer::RenderFrameContext& context
		) override;

	};
}
