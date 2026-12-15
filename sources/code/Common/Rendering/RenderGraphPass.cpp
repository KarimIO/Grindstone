#include <glm/detail/type_vec2.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <Common/Assert.hpp>
#include <Common/Containers/ResourceCache.hpp>
#include <Common/Graphics/Buffer.hpp>
#include <Common/Graphics/CommandBuffer.hpp>
#include <Common/Graphics/DescriptorSet.hpp>
#include <Common/Graphics/DescriptorSetLayout.hpp>
#include <Common/Graphics/Formats.hpp>
#include <Common/Graphics/Image.hpp>
#include <Common/Rect.hpp>
#include <Common/Rendering/RenderGraphPass.hpp>
#include <EngineCore/EngineCore.hpp>

using namespace Grindstone::Renderer;

void Grindstone::Renderer::RenderGraphPass::SubmitBarriers(Grindstone::Renderer::RenderGraphContext& context) {
	if (imageBarriers.empty() && bufferBarriers.empty()) {
		return;
	}

	context.commandBuffer->PipelineBarrier(
		bufferBarriers.data(),
		static_cast<uint32_t>(bufferBarriers.size()),
		imageBarriers.data(),
		static_cast<uint32_t>(imageBarriers.size())
	);
}

struct ImageUsageSyncInfo {
	Grindstone::GraphicsAPI::PipelineStageBit stageMask;
	Grindstone::GraphicsAPI::AccessFlags accessMask;
	Grindstone::GraphicsAPI::ImageLayout layout;
};

static Grindstone::GraphicsAPI::PipelineStageBit DeriveShaderStageMask(Grindstone::GraphicsAPI::ShaderStageBit visibility) {
	Grindstone::GraphicsAPI::PipelineStageBit mask = Grindstone::GraphicsAPI::PipelineStageBit::None;

	if (static_cast<uint8_t>(visibility) & static_cast<uint8_t>(Grindstone::GraphicsAPI::ShaderStageBit::Vertex))
		mask |= Grindstone::GraphicsAPI::PipelineStageBit::VertexShader;

	if (static_cast<uint8_t>(visibility) & static_cast<uint8_t>(Grindstone::GraphicsAPI::ShaderStageBit::Fragment))
		mask |= Grindstone::GraphicsAPI::PipelineStageBit::FragmentShader;

	if (static_cast<uint8_t>(visibility) & static_cast<uint8_t>(Grindstone::GraphicsAPI::ShaderStageBit::Compute))
		mask |= Grindstone::GraphicsAPI::PipelineStageBit::ComputeShader;

	return mask;
}

static Grindstone::GraphicsAPI::ImageLayout DeriveDepthStencilLayout(
	bool isDepth, bool isStencil,
	bool isRead, bool isWrite
) {
	// TODO: Fix Stencil and DepthStencil variatns
	if (isDepth && isStencil) {
		if (isRead && !isWrite) return Grindstone::GraphicsAPI::ImageLayout::DepthRead;
		return Grindstone::GraphicsAPI::ImageLayout::DepthWrite;
	}

	if (isDepth) {
		if (isRead && !isWrite) return Grindstone::GraphicsAPI::ImageLayout::DepthRead;
		return Grindstone::GraphicsAPI::ImageLayout::DepthWrite;
	}

	if (isStencil) {
		if (isRead && !isWrite) return Grindstone::GraphicsAPI::ImageLayout::DepthRead;
		return Grindstone::GraphicsAPI::ImageLayout::DepthWrite;
	}

	return Grindstone::GraphicsAPI::ImageLayout::Undefined;
}

static ImageUsageSyncInfo DeriveImageSyncInfo(
	RenderGraphImageUsage usage,
	Grindstone::GraphicsAPI::ShaderStageBit visibility = Grindstone::GraphicsAPI::ShaderStageBit::AllGraphics
) {
	const bool isRead = Any(usage & RenderGraphImageUsage::Read);
	const bool isWrite = Any(usage & RenderGraphImageUsage::Write);
	const bool isSampled = Any(usage & RenderGraphImageUsage::Sampled);
	const bool isStorage = Any(usage & RenderGraphImageUsage::Storage);
	const bool isColor = Any(usage & RenderGraphImageUsage::ColorAttachment);
	const bool isDepth = Any(usage & RenderGraphImageUsage::DepthAttachment);
	const bool isStencil = Any(usage & RenderGraphImageUsage::StencilAttachment);
	const bool isSubpassInput = Any(usage & RenderGraphImageUsage::SubpassInputAttachment);
	const bool isTransfer = Any(usage & RenderGraphImageUsage::Transfer);

	Grindstone::GraphicsAPI::PipelineStageBit stageMask = Grindstone::GraphicsAPI::PipelineStageBit::None;
	Grindstone::GraphicsAPI::AccessFlags accessMask = Grindstone::GraphicsAPI::AccessFlags::None;
	Grindstone::GraphicsAPI::ImageLayout layout = Grindstone::GraphicsAPI::ImageLayout::Undefined;

	// Transfer
	if (isTransfer) {
		if (isRead) {
			stageMask |= Grindstone::GraphicsAPI::PipelineStageBit::Transfer;
			accessMask |= Grindstone::GraphicsAPI::AccessFlags::TransferRead;
			layout = Grindstone::GraphicsAPI::ImageLayout::TransferSrc;
		}
		if (isWrite) {
			stageMask |= Grindstone::GraphicsAPI::PipelineStageBit::Transfer;
			accessMask |= Grindstone::GraphicsAPI::AccessFlags::TransferWrite;
			layout = Grindstone::GraphicsAPI::ImageLayout::TransferDst;
		}
		// Transfer is mutually exclusive with other usage types
		// so return early — no further flag combinations are valid
		return { stageMask, accessMask, layout };
	}

	// Color Attachment
	if (isColor) {
		stageMask |= Grindstone::GraphicsAPI::PipelineStageBit::ColorAttachmentOutput;

		if (isRead)  accessMask |= Grindstone::GraphicsAPI::AccessFlags::ColorAttachmentRead;
		if (isWrite) accessMask |= Grindstone::GraphicsAPI::AccessFlags::ColorAttachmentWrite;

		layout = Grindstone::GraphicsAPI::ImageLayout::ColorAttachment;
	}

	// Depth / Stencil Attachment
	if (isDepth || isStencil) {
		// Stage: early + late fragment tests cover all depth/stencil access
		stageMask |= Grindstone::GraphicsAPI::PipelineStageBit::EarlyFragmentTests
			| Grindstone::GraphicsAPI::PipelineStageBit::LateFragmentTests;

		if (isRead)  accessMask |= Grindstone::GraphicsAPI::AccessFlags::DepthStencilAttachmentRead;
		if (isWrite) accessMask |= Grindstone::GraphicsAPI::AccessFlags::DepthStencilAttachmentWrite;

		// Layout is determined by the combination of depth+stencil × read+write
		layout = DeriveDepthStencilLayout(isDepth, isStencil, isRead, isWrite);
	}

	// Sampled (shader read via sampler)
	if (isSampled && isRead) {
		stageMask |= DeriveShaderStageMask(visibility);
		accessMask |= Grindstone::GraphicsAPI::AccessFlags::ShaderRead;

		// Only set layout here if no attachment flags are present
		// Attachment flags take precedence and produce read-only variants
		if (!isDepth && !isStencil && !isColor && !isSubpassInput) {
			layout = Grindstone::GraphicsAPI::ImageLayout::ShaderRead;
		}
		// If combined with depth/stencil, layout stays as depth read-only variant
		// (DEPTH_READ_ONLY_OPTIMAL also permits shader sampling)
	}

	// Storage Image (shader read/write without sampler)
	if (isStorage) {
		stageMask |= DeriveShaderStageMask(visibility);

		if (isRead)  accessMask |= Grindstone::GraphicsAPI::AccessFlags::ShaderRead;
		if (isWrite) accessMask |= Grindstone::GraphicsAPI::AccessFlags::ShaderWrite;

		layout = Grindstone::GraphicsAPI::ImageLayout::General;
	}

	// Subpass Input Attachment
	if (isSubpassInput && isRead) {
		stageMask |= Grindstone::GraphicsAPI::PipelineStageBit::FragmentShader;
		accessMask |= Grindstone::GraphicsAPI::AccessFlags::InputAttachmentRead;
		layout = Grindstone::GraphicsAPI::ImageLayout::ShaderRead;
	}

	if (isStorage && (isColor || isDepth || isStencil)) {
		layout = Grindstone::GraphicsAPI::ImageLayout::General;
	}

	return { stageMask, accessMask, layout };
}

void Grindstone::Renderer::PipelineRenderGraphPass::RealizeResources(
	Grindstone::Renderer::RenderGraphContext& context,
	Grindstone::Renderer::RenderGraphFrameResources& frameResources
) {
	std::string passDescriptorSetName = name + " Pass Descriptor Set";
	std::string passDescriptorSetLayoutName = passDescriptorSetName + " Layout";
	
	const Grindstone::GraphicsAPI::ShaderStageBit stages = (type == GpuPassType::Compute)
		? Grindstone::GraphicsAPI::ShaderStageBit::Compute
		: Grindstone::GraphicsAPI::ShaderStageBit::AllGraphics;

	std::vector<Grindstone::GraphicsAPI::DescriptorSetLayout::Binding> layoutBindings;
	std::vector<Grindstone::GraphicsAPI::DescriptorSet::Binding> bindings;
	uint32_t currentBinding = 0;

	for (Grindstone::GraphicsAPI::Sampler* sampler : samplers) {
		layoutBindings.emplace_back(
			GraphicsAPI::DescriptorSetLayout::Binding{
				.bindingId = currentBinding++,
				.count = 1,
				.type = Grindstone::GraphicsAPI::BindingType::Sampler,
				.stages = stages
			}
		);
		bindings.emplace_back(GraphicsAPI::DescriptorSet::Binding::Sampler(sampler));
	}

	/*
	struct BoundView {
		ResourceId id;
		ImageViewDescription viewDesc;
		Grindstone::GraphicsAPI::BindingType type;
	};
	std::vector<BoundView> boundViews;
	*/

	std::vector<std::pair<ResourceId, RenderGraphImageUsage>> resourceUsages;

	for (const Grindstone::Renderer::PassImageDesc& imageDesc : imageDescs) {
		const ResourceId imageRef = imageDesc.ref.GetResourceIndex();

		// Accumulate usage per resource (used for barriers below)
		auto usageIt = std::find_if(
			resourceUsages.begin(), resourceUsages.end(),
			[imageRef](const auto& p) { return p.first == imageRef; });
		if (usageIt == resourceUsages.end()) {
			resourceUsages.emplace_back(imageRef, imageDesc.usage);
		} else {
			usageIt->second = usageIt->second | imageDesc.usage;
		}

		Grindstone::GraphicsAPI::Image* image = frameResources.GetImage(imageRef);

		if (!imageDesc.IsShaderInput()) {
			continue;
		}

		Grindstone::GraphicsAPI::BindingType bindingType;

		if (Any(imageDesc.usage & RenderGraphImageUsage::Sampled)) {
			bindingType = Grindstone::GraphicsAPI::BindingType::SampledImage;
		}
		else if (Any(imageDesc.usage & RenderGraphImageUsage::Storage)) {
			bindingType = Grindstone::GraphicsAPI::BindingType::StorageImage;
		}
		else {
			GS_ASSERT("Invalid image description type.");
		}

		/*
		const bool alreadyBound = std::any_of(
			boundViews.begin(), boundViews.end(),
			[&](const BoundView& b) {
				return b.id == imageRef && b.type == bindingType && b.viewDesc == imageDesc.viewDesc;
			}
		);
		if (alreadyBound) {
			continue;
		}
		boundViews.push_back({ imageRef, imageDesc.viewDesc, bindingType });
		*/

		Grindstone::GraphicsAPI::ImageView* imageView = frameResources.GetImageView(imageRef, imageDesc.viewDesc);
			
		if (bindingType == Grindstone::GraphicsAPI::BindingType::SampledImage) {
			bindings.emplace_back(GraphicsAPI::DescriptorSet::Binding::SampledImage(imageView));
		}
		else {
			bindings.emplace_back(GraphicsAPI::DescriptorSet::Binding::StorageImage(imageView));
		}

		layoutBindings.emplace_back(
			GraphicsAPI::DescriptorSetLayout::Binding{
				.bindingId = currentBinding++,
				.count = 1,
				.type = bindingType,
				.stages = stages
			}
		);
	}

	// Barriers: one per resource, covering the whole image
	for (const auto& [imageRef, usage] : resourceUsages) {
		Grindstone::GraphicsAPI::Image* image =
			frameResources.GetImage(imageRef);

		auto [prevLayout, prevAccessFlags, prevPipelineStage] = frameResources.GetLayout(imageRef);
		auto [newStageMask, newAccessMask, newImageLayout] = DeriveImageSyncInfo(usage);

		if (
			prevLayout == newImageLayout &&
			prevAccessFlags == newAccessMask &&
			prevPipelineStage == newStageMask
		) {
			continue;
		}

		Grindstone::GraphicsAPI::ImageAspectBits imageAspect = Any(GraphicsAPI::GetFormatDepthStencilType(image->GetFormat()) & GraphicsAPI::FormatDepthStencilType::Depth)
			? Grindstone::GraphicsAPI::ImageAspectBits::Depth
			: Grindstone::GraphicsAPI::ImageAspectBits::Color;

		imageBarriers.emplace_back(Grindstone::GraphicsAPI::ImageBarrier{
			.image = image,
			.srcStageMask = prevPipelineStage,
			.dstStageMask = newStageMask,
			.oldLayout = prevLayout,
			.newLayout = newImageLayout,
			.srcAccess = prevAccessFlags,
			.dstAccess = newAccessMask,
			.imageAspect = imageAspect,
			.baseMipLevel = 0,
			.levelCount = image->GetMipLevels(),
			.baseArrayLayer = 0,
			.layerCount = image->GetArrayLayers()
		});

		frameResources.SetLayout(imageRef, newImageLayout, newAccessMask, newStageMask);
	}

	for (const Grindstone::Renderer::PassBufferDesc& bufferDesc : bufferDescs) {
		/*
		if (bufferDesc.accessType != AccessType::Write) {
			layoutBindings.emplace_back(
				Grindstone::GraphicsAPI::DescriptorSetLayout::Binding{
					.
				}
			);

			bindings.emplace_back(
				Grindstone::GraphicsAPI::DescriptorSet::Binding::
			);
		}
		*/
	}

	std::vector<Grindstone::GraphicsAPI::DescriptorSetLayoutRef> descriptorSetLayouts{
		context.globalDescriptorSetLayout
	};

	if (layoutBindings.size() > 0) {
		Grindstone::GraphicsAPI::DescriptorSetLayout::CreateInfo descriptorSetLayoutCreateInfo{
			.debugName = passDescriptorSetLayoutName.c_str(),
			.bindings = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, layoutBindings.data(), layoutBindings.size() }
		};

		passDescriptorSetLayout = context.graphicsCore->GetOrCreateDescriptorSetLayoutFromCache(descriptorSetLayoutCreateInfo);

		Grindstone::GraphicsAPI::DescriptorSet::CreateInfo descriptorSetCreateInfo{
			.debugName = passDescriptorSetName.c_str(),
			.layout = passDescriptorSetLayout.Get(),
			.bindings = bindings.data(),
			.bindingCount = static_cast<uint32_t>(bindings.size())
		};

		auto descriptorSet = passDescriptorSet = context.graphicsCore->CreateDescriptorSet(descriptorSetCreateInfo);
		descriptorSetLayouts.emplace_back(passDescriptorSetLayout);
		EngineCore& engineCore = EngineCore::GetInstance();
		engineCore.PushDeletion(
			[descriptorSet]() {
				Grindstone::EngineCore::GetInstance().GetGraphicsCore()->DeleteDescriptorSet(descriptorSet);
			}
		);
	}
	else {
		passDescriptorSet = nullptr;
	}

	Grindstone::GraphicsAPI::PipelineLayout::CreateInfo pipelineLayoutCreateInfo{
		.debugName = name.c_str(),
		.descriptorSetLayouts = { &Grindstone::Memory::AllocatorCore::GetAllocatorState()->dynamicAllocator, descriptorSetLayouts.data(), descriptorSetLayouts.size() }
	};

	pipelineLayout = context.graphicsCore->GetOrCreatePipelineLayoutFromCache(pipelineLayoutCreateInfo);
}

void Grindstone::Renderer::ComputeRenderGraphPassBase::PrepareComputePass(Grindstone::Renderer::RenderGraphContext& context) {
	SubmitBarriers(context);

	std::vector<GraphicsAPI::DescriptorSet*> descriptorSets = {
		context.globalDescriptorSet
	};

	if (passDescriptorSet != nullptr) {
		descriptorSets.emplace_back(passDescriptorSet);
	}

	context.commandBuffer->BindComputeDescriptorSet(pipelineLayout.Get(), descriptorSets.data(), 0, descriptorSets.size());
}

Grindstone::Math::IntRect2D Grindstone::Renderer::GraphicsRenderGraphPassBase::PrepareGraphicsPass(
	Grindstone::Renderer::RenderGraphContext& context,
	Grindstone::Renderer::RenderGraphFrameResources& frameResources
) {
	SubmitBarriers(context);

	Grindstone::Math::IntRect2D renderingArea = metaRenderingArea.Resolve(context.swapchainSize);

	std::vector<GraphicsAPI::RenderAttachment> colorAttachments;
	std::optional<GraphicsAPI::RenderAttachment> depthAttachment;

	for (const PassImageDesc& desc : imageDescs) {
		if (!desc.IsAttachment()) {
			continue;
		}

		GraphicsAPI::ImageView* imageView = frameResources.GetImageView(desc.ref.resourceIndex);

		if (Any(desc.usage & RenderGraphImageUsage::ColorAttachment)) {
			colorAttachments.emplace_back(
				GraphicsAPI::RenderAttachment{
				.imageView = imageView,
					.imageLayout = Grindstone::GraphicsAPI::ImageLayout::ColorAttachment,
					.loadOp = desc.attachment.loadOp,
					.storeOp = Grindstone::GraphicsAPI::StoreOp::Store,
					.clearValue = desc.attachment.clearValue
				}
			);
		}
		else {
			depthAttachment = GraphicsAPI::RenderAttachment{
				.imageView = imageView,
				.imageLayout = (Any(desc.usage & RenderGraphImageUsage::Read)
					? Grindstone::GraphicsAPI::ImageLayout::DepthRead
					: Grindstone::GraphicsAPI::ImageLayout::DepthWrite),
				.loadOp = desc.attachment.loadOp,
				.storeOp = Grindstone::GraphicsAPI::StoreOp::Store,
				.clearValue = desc.attachment.clearValue
			};
		}
	}

	context.commandBuffer->BeginRendering(
		name.c_str(),
		renderingArea,
		colorAttachments.data(),
		static_cast<uint32_t>(colorAttachments.size()),
		depthAttachment.has_value() ? &depthAttachment.value() : nullptr
	);

	std::vector<GraphicsAPI::DescriptorSet*> descriptorSets = {
		context.globalDescriptorSet
	};

	if (passDescriptorSet != nullptr) {
		descriptorSets.emplace_back(passDescriptorSet);
	}

	context.commandBuffer->BindGraphicsDescriptorSet(pipelineLayout.Get(), descriptorSets.data(), 0, descriptorSets.size());

	context.commandBuffer->SetViewport(
		static_cast<float>(renderingArea.offset.x),
		static_cast<float>(renderingArea.offset.y),
		static_cast<float>(renderingArea.extent.x),
		static_cast<float>(renderingArea.extent.y)
	);
	context.commandBuffer->SetScissor(
		renderingArea.offset.x,
		renderingArea.offset.y,
		renderingArea.extent.x,
		renderingArea.extent.y
	);

	return renderingArea;
}

void Grindstone::Renderer::GraphicsRenderGraphPassBase::EndGraphicsPass(Grindstone::Renderer::RenderGraphContext& context) {
	context.commandBuffer->EndRendering();
}

void Grindstone::Renderer::TransferRenderGraphPass::RealizeResources(
	Grindstone::Renderer::RenderGraphContext& context,
	Grindstone::Renderer::RenderGraphFrameResources& frameResources
) {
}

void Grindstone::Renderer::TransferRenderGraphPass::Execute(
	Grindstone::Renderer::RenderGraphContext& context,
	Grindstone::Renderer::RenderGraphFrameResources& frameResources
) {
	SubmitBarriers(context);

	for (const ImageTransfer& copy : imageTransfers) {
		GraphicsAPI::ImageAspectBits aspect = GraphicsAPI::ImageAspectBits::Color;
		Grindstone::GraphicsAPI::Image* srcImg = copy.src;
		Grindstone::GraphicsAPI::Image* dstImg = copy.dst;

		context.commandBuffer->BlitImage(
			srcImg, dstImg,
			GraphicsAPI::ImageLayout::TransferSrc,
			GraphicsAPI::ImageLayout::TransferDst,
			copy.filter,
			copy.srcRegion,
			copy.dstRegion
		);
	}

	for (const BufferTransfer& copy : bufferTransfers) {
		GraphicsAPI::Buffer* dstBuffer = copy.dstBuff;
		GraphicsAPI::Buffer* srcBuffer = copy.srcBuff;

		context.commandBuffer->CopyBufferRegion(
			srcBuffer,
			dstBuffer,
			copy.size,
			copy.srcOffset,
			copy.dstOffset
		);
	}
}

void Grindstone::Renderer::PresentRenderGraphPass::RealizeResources(
	Grindstone::Renderer::RenderGraphContext& context,
	Grindstone::Renderer::RenderGraphFrameResources& frameResources
) {
}

void Grindstone::Renderer::PresentRenderGraphPass::Execute(
	Grindstone::Renderer::RenderGraphContext& context,
	Grindstone::Renderer::RenderGraphFrameResources& frameResources
) {
	SubmitBarriers(context);
}
