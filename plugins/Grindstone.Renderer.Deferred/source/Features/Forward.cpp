#include <Common/Logger.hpp>
#include <EngineCore/AssetRenderer/AssetRendererManager.hpp>
#include <EngineCore/WorldContext/WorldContextSet.hpp>

#include <Grindstone.Renderer.Deferred/include/DeferredRendererCommon.hpp>
#include <Grindstone.Renderer.Deferred/include/Features/Forward.hpp>
#include <Grindstone.Renderer.Deferred/include/Features/Gbuffer.hpp>

void Grindstone::Renderer::Forward::Bind(
	Grindstone::Renderer::RenderGraphBuilder& renderGraphBuilder,
	Grindstone::Renderer::RenderFrameContext& context
) {
	auto gbufferDataResponse = context.blackboard.GetValue<Grindstone::Renderer::GbufferData>();
	if (gbufferDataResponse.HasError()) {
		GPRINT_ERROR(LogSource::Rendering, "Forward Pass: Unable to get Gbuffer: {}", gbufferDataResponse.GetError());
		return;
	}
	Grindstone::Renderer::GbufferData gbufferData = gbufferDataResponse.GetValue();
	
	auto inputRefResponse = context.blackboard.GetValue<Grindstone::Renderer::RenderGraphBuilderResourceRef>("SceneColor");
	if (inputRefResponse.HasError()) {
		GPRINT_ERROR(LogSource::Rendering, "Forward Pass: Unable to get Scene Color: {}", inputRefResponse.GetError());
		return;
	}
	Grindstone::Renderer::RenderGraphBuilderResourceRef sceneColorRef = inputRefResponse.GetValue();

	auto pushGeometryRenderingStatsCallback = context.blackboard.GetValue<std::function<void(const Grindstone::Rendering::GeometryRenderStats&)>>("PushGeometryRenderingStatsCallback").GetValue();

	for (const RenderFrameViewContext& view : context.views) {
		const glm::mat4& projectionMatrix = view.projectionMatrix;
		const glm::mat4& viewMatrix = view.viewMatrix;

		Grindstone::Renderer::RenderGraphBuilderResourceRef forwardPassRef = renderGraphBuilder.CreateGraphicsPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>(
			"Forward",
			MetaRect::Swapchain(),
			[depthImageRef=gbufferData.depthRef, sceneColorRef](Renderer::GraphicsRenderGraphBuilderPass<Grindstone::Renderer::RenderGraphBuilderResourceRef>& renderPass) -> Renderer::RenderGraphBuilderResourceRef {
				RenderGraphBuilderResourceRef sceneColorWithForwardRef = renderPass.ReadWriteColorAttachment(sceneColorRef);
				renderPass.ReadDepthAttachment(depthImageRef);

				return sceneColorWithForwardRef;
			},
			[projectionMatrix, viewMatrix, pushGeometryRenderingStatsCallback](
				Grindstone::Math::IntRect2D viewportArea,
				const Renderer::RenderGraphContext& cxt,
				const Grindstone::Renderer::RenderGraphFrameResources& frameResources,
				Grindstone::Renderer::RenderGraphBuilderResourceRef& data
			) {
				Grindstone::EngineCore& engineCore = Grindstone::EngineCore::GetInstance();
				Grindstone::WorldContextSet* cxtSet = cxt.worldContextSet;
				GraphicsAPI::CommandBuffer* cmd = cxt.commandBuffer;
				engineCore.assetRendererManager->SetEngineDescriptorSet(cxt.globalDescriptorSet);

				Grindstone::Rendering::RenderViewData renderViewData{
					.projectionMatrix = projectionMatrix,
					.viewMatrix = viewMatrix,
					.renderArea = viewportArea
				};

				Grindstone::Rendering::AssetRenderQueueContext renderQueueCxt{
					.viewData = renderViewData,
					.registry = cxtSet->GetEntityRegistry(),
					.renderQueueHash = geometryTransparentRenderPassKey,
					.filter = {}
				};
				const Grindstone::Rendering::GeometryRenderStats stats = engineCore.assetRendererManager->RenderQueue("GeometryTransparent", cmd, renderQueueCxt);
				pushGeometryRenderingStatsCallback(stats);
			}
		);

		context.blackboard.SetValue<RenderGraphBuilderResourceRef>("SceneColor", forwardPassRef);
	}
}
