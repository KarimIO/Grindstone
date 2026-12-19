#include <cstring>

#include <Common/Logger.hpp>

#include <Graphics/Formats.hpp>

#include <Grindstone.RHI.Vulkan/include/VulkanBuffer.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanCommandBuffer.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanComputePipeline.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanCore.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanDescriptorSet.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanFormat.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanFramebuffer.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanGraphicsPipeline.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanImage.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanPipelineLayout.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanRenderPass.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanVertexArrayObject.hpp>

PFN_vkCmdBeginDebugUtilsLabelEXT pfnVkCmdBeginDebugUtilsLabelEXT;
PFN_vkCmdEndDebugUtilsLabelEXT pfnVkCmdEndDebugUtilsLabelEXT;
PFN_vkCmdBeginRenderingKHR pfnVkCmdBeginRenderingKHR;
PFN_vkCmdEndRenderingKHR pfnVkCmdEndRenderingKHR;

namespace Base = Grindstone::GraphicsAPI;
namespace Vulkan = Grindstone::GraphicsAPI::Vulkan;

void Vulkan::CommandBuffer::SetupDebugLabelUtils(VkInstance instance) {
	pfnVkCmdBeginDebugUtilsLabelEXT = (PFN_vkCmdBeginDebugUtilsLabelEXT)vkGetInstanceProcAddr(instance, "vkCmdBeginDebugUtilsLabelEXT");
	pfnVkCmdEndDebugUtilsLabelEXT = (PFN_vkCmdEndDebugUtilsLabelEXT)vkGetInstanceProcAddr(instance, "vkCmdEndDebugUtilsLabelEXT");
	pfnVkCmdBeginRenderingKHR = (PFN_vkCmdBeginRenderingKHR)vkGetInstanceProcAddr(instance, "vkCmdBeginRenderingKHR");
	pfnVkCmdEndRenderingKHR = (PFN_vkCmdEndRenderingKHR)vkGetInstanceProcAddr(instance, "vkCmdEndRenderingKHR");
}

VkCommandBuffer Vulkan::CommandBuffer::GetCommandBuffer()	{
	return commandBuffer;
}

Vulkan::CommandBuffer::CommandBuffer(const CreateInfo& createInfo) {
	Vulkan::Core& vkCore = Vulkan::Core::Get();
	VkDevice device = vkCore.GetDevice();

	VkCommandBufferAllocateInfo allocInfo = {};
	allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
	allocInfo.commandPool = vkCore.GetGraphicsCommandPool();
	allocInfo.level = createInfo.secondaryInfo.isSecondary
		? VK_COMMAND_BUFFER_LEVEL_SECONDARY
		: VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	allocInfo.commandBufferCount = 1;

	if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer) != VK_SUCCESS) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "Failed to allocate command buffers!");
	}

	if (createInfo.debugName != nullptr) {
		vkCore.NameObject(VK_OBJECT_TYPE_COMMAND_BUFFER, commandBuffer, createInfo.debugName);
	}
	else {
		GPRINT_FATAL(LogSource::GraphicsAPI, "Unnamed Command Buffer!");
	}

	secondaryInfo = createInfo.secondaryInfo;

	beginInfo = {};
	beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	beginInfo.flags = 0; //VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;

	if (createInfo.secondaryInfo.isSecondary) {
		beginInfo.flags |= VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
		Vulkan::Framebuffer* framebuffer = static_cast<Vulkan::Framebuffer *>(createInfo.secondaryInfo.framebuffer);
		Vulkan::RenderPass* renderPass = static_cast<Vulkan::RenderPass *>(createInfo.secondaryInfo.renderPass);
		VkCommandBufferInheritanceInfo inheritenceInfo = {
			.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO,
			.pNext = nullptr,
			.renderPass = renderPass->GetRenderPassHandle(),
			.framebuffer = framebuffer->GetFramebuffer(),
			.occlusionQueryEnable = VK_FALSE,
			.pipelineStatistics = 0,
		};
		inheritenceInfo.subpass = 0;
		beginInfo.pInheritanceInfo = &inheritenceInfo;
	}
}

Vulkan::CommandBuffer::~CommandBuffer() {
	Vulkan::Core& vkCore = Vulkan::Core::Get();
	VkDevice device = vkCore.GetDevice();
	vkFreeCommandBuffers(device, vkCore.GetGraphicsCommandPool(), 1u, &commandBuffer);
}

void Vulkan::CommandBuffer::BeginCommandBuffer() {
	vkResetCommandBuffer(commandBuffer, 0);
	vkBeginCommandBuffer(commandBuffer, &beginInfo);
}

void Vulkan::CommandBuffer::ResetTimestamps() {
	VkQueryPool queryPool = Vulkan::Core::Get().GetQueryPool();
	vkCmdResetQueryPool(commandBuffer, queryPool, 0, 1024u);
}

void Vulkan::CommandBuffer::WriteTimestamp(GraphicsAPI::PipelineStageBit pipelineStage, uint32_t queryIndex) {
	VkQueryPool queryPool = Vulkan::Core::Get().GetQueryPool();
	vkCmdWriteTimestamp(commandBuffer, TranslatePipelineStageToVulkan(pipelineStage), queryPool, queryIndex);
}

void Vulkan::CommandBuffer::ClearAttachments(ClearAttachment* attachments, uint32_t attachmentCount, ClearRect* rects, uint32_t rectCount) {
	std::vector<VkClearAttachment> vkAttachments;
	vkAttachments.resize(attachmentCount);
	std::vector<VkClearRect> vkClearRect;
	vkClearRect.resize(rectCount);

	for (uint32_t i = 0; i < attachmentCount; ++i) {
		auto& src = attachments[i];
		auto& dst = vkAttachments[i];
		dst.aspectMask = TranslateImageAspectBitsToVulkan(src.aspectMask);
		std::memcpy(&dst.clearValue, &src.clearValue, sizeof(VkClearValue));
		dst.colorAttachment = src.colorAttachmentIndex;
	}

	for (uint32_t i = 0; i < rectCount; ++i) {
		auto& src = rects[i];
		auto& dst = vkClearRect[i];
		dst.baseArrayLayer = src.baseArrayLayer;
		dst.layerCount = src.layerCount;
		dst.rect = {
			.offset = { src.rect.offset.x, src.rect.offset.y },
			.extent = { src.rect.extent.x, src.rect.extent.y }
		};
	}

	vkCmdClearAttachments(commandBuffer, attachmentCount, vkAttachments.data(), rectCount, vkClearRect.data());
}

void Vulkan::CommandBuffer::BindRenderPass(
	GraphicsAPI::RenderPass* renderPass,
	GraphicsAPI::Framebuffer* framebuffer,
	Grindstone::Math::IntRect2D rect,
	ClearColor* colorClearValues,
	uint32_t colorClearCount,
	ClearDepthStencil depthStencilClearValue
) {
	Vulkan::RenderPass *vulkanRenderPass = static_cast<Vulkan::RenderPass*>(renderPass);
	Vulkan::Framebuffer *vulkanFramebuffer = static_cast<Vulkan::Framebuffer*>(framebuffer);
	VkRenderPassBeginInfo renderPassInfo{};
	renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	renderPassInfo.renderPass = vulkanRenderPass->GetRenderPassHandle();
	renderPassInfo.framebuffer = vulkanFramebuffer->GetFramebuffer();
	renderPassInfo.renderArea.offset = { rect.offset.x, rect.offset.y };
	renderPassInfo.renderArea.extent = { rect.extent.x, rect.extent.y };

	size_t clearColorCount = colorClearCount;
	clearColorCount += vulkanRenderPass->shouldClearDepthOnLoad ? 1 : 0;

	std::vector<VkClearValue> clearColor;
	clearColor.resize(clearColorCount);
	for (size_t i = 0; i < colorClearCount; i++) {
		std::memcpy(&clearColor[i].color, &colorClearValues[i], sizeof(VkClearValue));
	}

	if (vulkanRenderPass->shouldClearDepthOnLoad) {
		clearColor[colorClearCount].depthStencil = {
			depthStencilClearValue.depth,
			depthStencilClearValue.stencil
		};
	}

	renderPassInfo.clearValueCount = static_cast<uint32_t>(clearColor.size());
	renderPassInfo.pClearValues = clearColor.data();

	VkDebugUtilsLabelEXT labelInfo{};
	labelInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
	labelInfo.pLabelName = renderPass->GetDebugName();
	labelInfo.pNext = nullptr;

	if (labelInfo.color != nullptr) {
		const float* debugColor = renderPass->GetDebugColor();
		labelInfo.color[0] = debugColor[0];
		labelInfo.color[1] = debugColor[1];
		labelInfo.color[2] = debugColor[2];
		labelInfo.color[3] = debugColor[3];
	}

	pfnVkCmdBeginDebugUtilsLabelEXT(commandBuffer, &labelInfo);
	vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
}

void Vulkan::CommandBuffer::UnbindRenderPass() {
	vkCmdEndRenderPass(commandBuffer);
	pfnVkCmdEndDebugUtilsLabelEXT(commandBuffer);
}

void Vulkan::CommandBuffer::BeginRendering(
	const char* name,
	Grindstone::Math::IntRect2D rect,
	RenderAttachment* colorAttachments,
	uint32_t attachmentCount,
	RenderAttachment* depthAttachment,
	RenderAttachment* stencilAttachment,
	float* debugColor
) {
	VkDebugUtilsLabelEXT labelInfo{};
	labelInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
	labelInfo.pLabelName = name;
	labelInfo.pNext = nullptr;

	if (debugColor != nullptr) {
		labelInfo.color[0] = debugColor[0];
		labelInfo.color[1] = debugColor[1];
		labelInfo.color[2] = debugColor[2];
		labelInfo.color[3] = debugColor[3];
	}

	std::vector<VkRenderingAttachmentInfoKHR> colorAttachmentInfos;
	VkRenderingAttachmentInfoKHR depthAttachmentInfo;
	VkRenderingAttachmentInfoKHR stencilAttachmentInfo;

	for (uint32_t i = 0; i < attachmentCount; ++i) {
		RenderAttachment& attachment = colorAttachments[i];
		Grindstone::GraphicsAPI::Vulkan::ImageView* image = static_cast<Grindstone::GraphicsAPI::Vulkan::ImageView*>(attachment.imageView);
		VkImageView imageView = image->GetNativeImageView();
		GS_ASSERT(imageView != nullptr);
		colorAttachmentInfos.emplace_back(
			VkRenderingAttachmentInfoKHR{
				.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
				.imageView = imageView,
				.imageLayout = TranslateImageLayoutToVulkan(attachment.imageLayout),
				.loadOp = TranslateLoadOpToVulkan(attachment.loadOp),
				.storeOp = TranslateStoreOpToVulkan(attachment.storeOp),
				.clearValue = TranslateClearUnionToVulkan(attachment.clearValue)
			}
		);
	}

	if (depthAttachment != nullptr) {
		Grindstone::GraphicsAPI::Vulkan::ImageView* depthImage = static_cast<Grindstone::GraphicsAPI::Vulkan::ImageView*>(depthAttachment->imageView);
		depthAttachmentInfo = VkRenderingAttachmentInfoKHR{
			.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
			.imageView = depthImage->GetNativeImageView(),
			.imageLayout = TranslateImageLayoutToVulkan(depthAttachment->imageLayout),
			.loadOp = TranslateLoadOpToVulkan(depthAttachment->loadOp),
			.storeOp = TranslateStoreOpToVulkan(depthAttachment->storeOp),
			.clearValue = TranslateClearUnionToVulkan(depthAttachment->clearValue)
		};
	}

	if (stencilAttachment != nullptr) {
		Grindstone::GraphicsAPI::Vulkan::ImageView* stencilImage = static_cast<Grindstone::GraphicsAPI::Vulkan::ImageView*>(stencilAttachment->imageView);
		VkImageView stencilImageView = stencilImage->GetNativeImageView();
		GS_ASSERT(stencilImageView != nullptr);
		stencilAttachmentInfo = VkRenderingAttachmentInfoKHR{
			.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
			.imageView = stencilImageView,
			.imageLayout = TranslateImageLayoutToVulkan(stencilAttachment->imageLayout),
			.loadOp = TranslateLoadOpToVulkan(stencilAttachment->loadOp),
			.storeOp = TranslateStoreOpToVulkan(stencilAttachment->storeOp),
			.clearValue = TranslateClearUnionToVulkan(stencilAttachment->clearValue)
		};
	}

	const VkRect2D renderArea = {
		rect.offset.x,
		rect.offset.y,
		rect.extent.x,
		rect.extent.y
	};

	const VkRenderingInfoKHR renderInfo{
		.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
		.renderArea = renderArea,
		.layerCount = 1,
		.colorAttachmentCount = static_cast<uint32_t>(colorAttachmentInfos.size()),
		.pColorAttachments = colorAttachmentInfos.data(),
		.pDepthAttachment = depthAttachment != nullptr ? &depthAttachmentInfo : nullptr,
		.pStencilAttachment = stencilAttachment != nullptr ? &stencilAttachmentInfo : nullptr
	};

	pfnVkCmdBeginDebugUtilsLabelEXT(commandBuffer, &labelInfo);
	pfnVkCmdBeginRenderingKHR(commandBuffer, &renderInfo);
}

void Vulkan::CommandBuffer::EndRendering() {
	pfnVkCmdEndRenderingKHR(commandBuffer);
	pfnVkCmdEndDebugUtilsLabelEXT(commandBuffer);
}

void Vulkan::CommandBuffer::BeginDebugLabelSection(const char* name, float color[4]) {
	VkDebugUtilsLabelEXT labelInfo{};
	labelInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
	labelInfo.pLabelName = name;
	labelInfo.pNext = nullptr;

	if (color != nullptr) {
		labelInfo.color[0] = color[0];
		labelInfo.color[1] = color[1];
		labelInfo.color[2] = color[2];
		labelInfo.color[3] = color[3];
	}

	pfnVkCmdBeginDebugUtilsLabelEXT(commandBuffer, &labelInfo);
}

void Vulkan::CommandBuffer::EndDebugLabelSection() {
	pfnVkCmdEndDebugUtilsLabelEXT(commandBuffer);
}

void Vulkan::CommandBuffer::BindGraphicsDescriptorSet(
	const Base::PipelineLayout* pipelineLayout,
	const Base::DescriptorSet* const * descriptorSets,
	uint32_t descriptorSetOffset,
	uint32_t descriptorSetCount
) {
	const Vulkan::PipelineLayout *vkPipelineLayout = static_cast<const Vulkan::PipelineLayout *>(pipelineLayout);
	BindDescriptorSet(vkPipelineLayout->GetPipelineLayout(), VK_PIPELINE_BIND_POINT_GRAPHICS, descriptorSets, descriptorSetOffset, descriptorSetCount);
}

void Vulkan::CommandBuffer::BindComputeDescriptorSet(
	const Base::PipelineLayout* pipelineLayout,
	const Base::DescriptorSet* const * descriptorSets,
	uint32_t descriptorSetOffset,
	uint32_t descriptorSetCount
) {
	const Vulkan::PipelineLayout* vkPipelineLayout = static_cast<const Vulkan::PipelineLayout*>(pipelineLayout);
	BindDescriptorSet(vkPipelineLayout->GetPipelineLayout(), VK_PIPELINE_BIND_POINT_COMPUTE, descriptorSets, descriptorSetOffset, descriptorSetCount);
}

void Vulkan::CommandBuffer::BindDescriptorSet(
	VkPipelineLayout pipelineLayout,
	VkPipelineBindPoint bindPoint,
	const Base::DescriptorSet* const * descriptorSets,
	uint32_t descriptorSetOffset,
	uint32_t descriptorSetCount
) {
	std::vector<VkDescriptorSet> vkDescriptorSets;
	vkDescriptorSets.reserve(descriptorSetCount);
	for (uint32_t i = 0; i < descriptorSetCount; i++) {
		auto descriptorPtr = descriptorSets[i];
		VkDescriptorSet desc = descriptorPtr != nullptr
			? static_cast<const Vulkan::DescriptorSet*>(descriptorPtr)->GetDescriptorSet()
			: nullptr;
		vkDescriptorSets.push_back(desc);
	}

	vkCmdBindDescriptorSets(
		commandBuffer,
		bindPoint,
		pipelineLayout,
		descriptorSetOffset,
		static_cast<uint32_t>(vkDescriptorSets.size()),
		vkDescriptorSets.data(),
		0,
		nullptr
	);
}

void Vulkan::CommandBuffer::BindCommandBuffers(
	GraphicsAPI::CommandBuffer** commandBuffers, uint32_t commandBuffersCount
) {
	std::vector<VkCommandBuffer> vkCommandBuffers;
	vkCommandBuffers.reserve(commandBuffersCount);
	for (size_t i = 0; i < commandBuffersCount; i++) {
		VkCommandBuffer cmd = static_cast<Vulkan::CommandBuffer *>(commandBuffers[i])->GetCommandBuffer();
		vkCommandBuffers.push_back(cmd);
	}

	vkCmdExecuteCommands(
		commandBuffer,
		static_cast<uint32_t>(vkCommandBuffers.size()),
		vkCommandBuffers.data()
	);
}

void Vulkan::CommandBuffer::BlitImage(
	Grindstone::GraphicsAPI::Image* src,
	Grindstone::GraphicsAPI::Image* dst,
	Grindstone::GraphicsAPI::ImageLayout oldLayout,
	Grindstone::GraphicsAPI::ImageLayout newLayout,
	Grindstone::GraphicsAPI::TextureFilter filter,
	Grindstone::Math::IntBox3D srcRegion,
	Grindstone::Math::IntBox3D dstRegion
) {
	Vulkan::Image* vkSrc = static_cast<Vulkan::Image*>(src);
	Vulkan::Image* vkDst = static_cast<Vulkan::Image*>(dst);

	VkImageLayout srcLayout = TranslateImageLayoutToVulkan(oldLayout);
	VkImageLayout dstLayout = TranslateImageLayoutToVulkan(newLayout);

	VkImageBlit blit{
		.srcSubresource = {
			.aspectMask = vkSrc->GetAspect(),
			.mipLevel = 0,
			.baseArrayLayer = 0,
			.layerCount = vkSrc->GetArrayLayers()
		},
		.srcOffsets = {
			{
				srcRegion.offset.x,
				srcRegion.offset.y,
				srcRegion.offset.z
			},
			{
				srcRegion.offset.x + static_cast<int32_t>(srcRegion.extent.x),
				srcRegion.offset.y + static_cast<int32_t>(srcRegion.extent.y),
				srcRegion.offset.z + static_cast<int32_t>(srcRegion.extent.z)
			}
		},
		.dstSubresource = {
			.aspectMask = vkDst->GetAspect(),
			.mipLevel = 0,
			.baseArrayLayer = 0,
			.layerCount = vkDst->GetArrayLayers()
		},
		.dstOffsets = {
			{
				dstRegion.offset.x,
				dstRegion.offset.y,
				dstRegion.offset.z
			},
			{
				dstRegion.offset.x + static_cast<int32_t>(dstRegion.extent.x),
				dstRegion.offset.y + static_cast<int32_t>(dstRegion.extent.y),
				dstRegion.offset.z + static_cast<int32_t>(dstRegion.extent.z)
			}
		},
	};

	VkFilter vkFilter = TranslateFilterToVulkan(filter);

	vkCmdBlitImage(commandBuffer, vkSrc->GetNativeImage(), srcLayout, vkDst->GetNativeImage(), dstLayout, 1, &blit, vkFilter);
}

void Vulkan::CommandBuffer::SetDepthBias(float biasConstantFactor, float biasSlopeFactor) {
	vkCmdSetDepthBias(
		commandBuffer,
		biasConstantFactor,
		0.0f,
		biasSlopeFactor
	);
}

void Vulkan::CommandBuffer::SetViewport(float offsetX, float offsetY, float width, float height, float depthMin, float depthMax) {
	VkViewport viewport{};
	viewport.x = offsetX;
	viewport.y = offsetY;
	viewport.width = width;
	viewport.height = height;
	viewport.minDepth = depthMin;
	viewport.maxDepth = depthMax;
	vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
}

void Vulkan::CommandBuffer::SetScissor(int32_t offsetX, int32_t offsetY, uint32_t width, uint32_t height) {
	VkRect2D scissor{};
	scissor.offset = { offsetX, offsetY };
	scissor.extent.width = width;
	scissor.extent.height = height;
	vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
}

void Vulkan::CommandBuffer::BindGraphicsPipeline(const Base::GraphicsPipeline* pipeline) {
	const Vulkan::GraphicsPipeline* vulkanPipeline = static_cast<const Vulkan::GraphicsPipeline*>(pipeline);
	vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vulkanPipeline->GetGraphicsPipeline());
}

void Vulkan::CommandBuffer::BindComputePipeline(const Base::ComputePipeline* pipeline) {
	const Vulkan::ComputePipeline * vulkanPipeline = static_cast<const Vulkan::ComputePipeline*>(pipeline);
	vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, vulkanPipeline->GetComputePipeline());
}

void Vulkan::CommandBuffer::BindVertexArrayObject(const Base::VertexArrayObject* vertexArrayObject) {
	const Vulkan::VertexArrayObject* vkVao = static_cast<const Vulkan::VertexArrayObject*>(vertexArrayObject);
	const auto& vkVertexBuffers = vkVao->GetVertexBuffers();

	BindVertexBuffers(vkVertexBuffers.data(), static_cast<uint32_t>(vkVertexBuffers.size()));
	BindIndexBuffer(vkVao->GetIndexBuffer());
}

void Vulkan::CommandBuffer::BindVertexBuffers(const Base::Buffer* const * vertexBuffers, uint32_t vertexBufferCount) {
	std::vector<VkBuffer> buffers;
	std::vector<VkDeviceSize> offsets;
	buffers.resize(vertexBufferCount);
	offsets.resize(vertexBufferCount);

	for (uint32_t i = 0; i < vertexBufferCount; ++i) {
		const Vulkan::Buffer *vb = static_cast<const Vulkan::Buffer*>(vertexBuffers[i]);
		buffers[i] = vb->GetBuffer();
		offsets[i] = 0;
	}

	vkCmdBindVertexBuffers(
		commandBuffer,
		0,
		vertexBufferCount,
		buffers.data(),
		offsets.data()
	);
}

void Vulkan::CommandBuffer::BindIndexBuffer(Base::Buffer* indexBuffer) {
	Vulkan::Buffer* vulkanIndexBuffer = static_cast<Vulkan::Buffer*>(indexBuffer);

	// TODO: Where can I get this from?
	VkIndexType indexType = false ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
	vkCmdBindIndexBuffer(commandBuffer, vulkanIndexBuffer->GetBuffer(), 0, indexType);
}

void Vulkan::CommandBuffer::DrawVertices(uint32_t vertexCount, uint32_t firstInstance, uint32_t instanceCount, int32_t vertexOffset) {
	vkCmdDraw(commandBuffer, vertexCount, instanceCount, vertexOffset, firstInstance);
}

void Vulkan::CommandBuffer::DrawIndices(uint32_t firstIndex, uint32_t indexCount, uint32_t firstInstance, uint32_t instanceCount, int32_t vertexOffset) {
	vkCmdDrawIndexed(commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
}

void Vulkan::CommandBuffer::DispatchCompute(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) {
	vkCmdDispatch(commandBuffer, groupCountX, groupCountY, groupCountZ);
}

void Vulkan::CommandBuffer::CopyBufferRegions(GraphicsAPI::Buffer* srcBuffer, GraphicsAPI::Buffer* dstBuffer, BufferCopyRegion* regions, uint32_t regionCount) {
	std::vector<VkBufferCopy2> vkRegions;

	for (uint32_t i = 0; i < regionCount; ++i) {
		BufferCopyRegion& region = regions[i];
		GS_ASSERT_ENGINE(region.srcOffset + region.size <= srcBuffer->GetSize());
		GS_ASSERT_ENGINE(region.dstOffset + region.size <= dstBuffer->GetSize());

		vkRegions.emplace_back(
			VkBufferCopy2{
				.sType = VK_STRUCTURE_TYPE_BUFFER_COPY_2,
				.pNext = nullptr,
				.srcOffset = region.srcOffset,
				.dstOffset = region.dstOffset,
				.size = region.size
			}
		);
	}

	const VkCopyBufferInfo2 copyBufferInfo{
		.sType = VK_STRUCTURE_TYPE_COPY_BUFFER_INFO_2,
		.pNext = nullptr,
		.srcBuffer = static_cast<Vulkan::Buffer*>(srcBuffer)->GetBuffer(),
		.dstBuffer = static_cast<Vulkan::Buffer*>(dstBuffer)->GetBuffer(),
		.regionCount = static_cast<uint32_t>(vkRegions.size()),
		.pRegions =  vkRegions.data(),
	};

	vkCmdCopyBuffer2(commandBuffer, &copyBufferInfo);
}

void Vulkan::CommandBuffer::CopyBufferRegion(GraphicsAPI::Buffer* srcBuffer, GraphicsAPI::Buffer* dstBuffer, uint64_t size, uint32_t srcOffset, uint32_t dstOffset) {
	if (size == 0) {
		size = srcBuffer->GetSize();
		GS_ASSERT_ENGINE_WITH_MESSAGE(srcBuffer->GetSize() == dstBuffer->GetSize(), "CopyBufferRegion: If size == 0, the buffer sizes must match - this is to ensure predictable functionality.");
	}

	GS_ASSERT_ENGINE(srcOffset + size <= srcBuffer->GetSize());
	GS_ASSERT_ENGINE(dstOffset + size <= dstBuffer->GetSize());
	
	const VkBufferCopy2 region{
		.sType = VK_STRUCTURE_TYPE_BUFFER_COPY_2,
		.pNext = nullptr,
		.srcOffset = srcOffset,
		.dstOffset = dstOffset,
		.size = size
	};

	const VkCopyBufferInfo2 copyBufferInfo{
		.sType = VK_STRUCTURE_TYPE_COPY_BUFFER_INFO_2,
		.pNext = nullptr,
		.srcBuffer = static_cast<Vulkan::Buffer*>(srcBuffer)->GetBuffer(),
		.dstBuffer = static_cast<Vulkan::Buffer*>(dstBuffer)->GetBuffer(),
		.regionCount = 1u,
		.pRegions = &region,
	};

	vkCmdCopyBuffer2(commandBuffer, &copyBufferInfo);
}

void Vulkan::CommandBuffer::PipelineBarrier(
	const GraphicsAPI::BufferBarrier* bufferBarriers, uint32_t bufferBarrierCount,
	const GraphicsAPI::ImageBarrier* imageBarriers, uint32_t imageBarrierCount
) {
	std::vector<VkBufferMemoryBarrier2> vkBufferBarriers;
	std::vector<VkImageMemoryBarrier2> vkImageBarriers;

	for (uint32_t index = 0; index < imageBarrierCount; ++index) {
		const GraphicsAPI::ImageBarrier& barrier = imageBarriers[index];

		Vulkan::Image* vulkanImage = static_cast<Vulkan::Image*>(barrier.image);

		vkImageBarriers.emplace_back(
			VkImageMemoryBarrier2{
				.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
				.srcStageMask = (VkPipelineStageFlags2)(barrier.srcStageMask),
				.srcAccessMask = (VkAccessFlags2)(barrier.srcAccess),
				.dstStageMask = (VkPipelineStageFlags2)(barrier.dstStageMask),
				.dstAccessMask = (VkAccessFlags2)(barrier.dstAccess),
				.oldLayout = TranslateImageLayoutToVulkan(barrier.oldLayout),
				.newLayout = TranslateImageLayoutToVulkan(barrier.newLayout),
				.srcQueueFamilyIndex = 0,
				.dstQueueFamilyIndex = 0,
				.image = vulkanImage->GetNativeImage(),
				.subresourceRange = {
					.aspectMask = TranslateImageAspectBitsToVulkan(barrier.imageAspect),
					.baseMipLevel = barrier.baseMipLevel,
					.levelCount = barrier.levelCount,
					.baseArrayLayer = barrier.baseArrayLayer,
					.layerCount = barrier.layerCount,
				}
			}
		);
	}

	for (uint32_t index = 0; index < bufferBarrierCount; ++index) {
		const GraphicsAPI::BufferBarrier& barrier = bufferBarriers[index];

		Vulkan::Buffer* vulkanBuffer = static_cast<Vulkan::Buffer*>(barrier.buffer);

		vkBufferBarriers.emplace_back(
			VkBufferMemoryBarrier2 {
				.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
				.srcStageMask = (VkPipelineStageFlags2)(barrier.srcStageMask),
				.srcAccessMask = (VkAccessFlags2)(barrier.srcAccess),
				.dstStageMask = (VkPipelineStageFlags2)(barrier.dstStageMask),
				.dstAccessMask = (VkAccessFlags2)(barrier.dstAccess),
				.srcQueueFamilyIndex = 0,
				.dstQueueFamilyIndex = 0,
				.buffer = vulkanBuffer->GetBuffer(),
				.offset = static_cast<VkDeviceSize>(barrier.offset),
				.size = static_cast<VkDeviceSize>(barrier.size)
			}
		);
	}

	VkDependencyInfo dependencyInfo{
		.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
		.pNext = nullptr,
		.dependencyFlags = VkDependencyFlags(),
		.memoryBarrierCount = 0u,
		.pMemoryBarriers = nullptr,
		.bufferMemoryBarrierCount = static_cast<uint32_t>(vkBufferBarriers.size()),
		.pBufferMemoryBarriers = vkBufferBarriers.data(),
		.imageMemoryBarrierCount = static_cast<uint32_t>(vkImageBarriers.size()),
		.pImageMemoryBarriers = vkImageBarriers.data()
	};

	vkCmdPipelineBarrier2(
		commandBuffer,
		&dependencyInfo
	);
}

void Vulkan::CommandBuffer::EndCommandBuffer() {
	vkEndCommandBuffer(commandBuffer);
}
