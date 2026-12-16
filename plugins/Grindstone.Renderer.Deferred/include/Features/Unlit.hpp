#pragma once

#include <Common/Rendering/RendererFeature.hpp>
#include <Common/Rendering/RenderGraph.hpp>
#include <EngineCore/Assets/AssetReference.hpp>
#include <EngineCore/Assets/PipelineSet/GraphicsPipelineAsset.hpp>

namespace Grindstone::Renderer {
	class Unlit : public Rendering::RendererFeature {
	public:
		Unlit() : Rendering::RendererFeature("Unlit", Rendering::DeferredRenderGraphOrderEvent::OpaqueUnlitGeometry) {}
		static const char* GetStaticFeatureName() { return "Unlit"; }
		virtual void Bind(
			Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
			Grindstone::Renderer::RenderFrameContext& context
		) override;

	};
}
