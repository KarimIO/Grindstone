#include <assert.h>
#include <vulkan/vulkan.h>

#include <Common/Logger.hpp>

#include <Grindstone.RHI.Vulkan/include/VulkanCore.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanFormat.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanImage.hpp>
#include <Grindstone.RHI.Vulkan/include/VulkanUtils.hpp>

namespace Vulkan = Grindstone::GraphicsAPI::Vulkan;

Vulkan::ImageView::ImageView(const ImageView::CreateInfo& createInfo) {
	image = createInfo.image;
	Grindstone::GraphicsAPI::Vulkan::Image* vkImageWrapper = static_cast<GraphicsAPI::Vulkan::Image*>(createInfo.image);

	format = (createInfo.format == GraphicsAPI::Format::Invalid)
				 ? vkImageWrapper->GetFormat()
				 : createInfo.format;

	aspect = vkImageWrapper->GetAspect();
	baseMip = createInfo.baseMip;
	baseLayer = createInfo.baseLayer;
	mipCount = (createInfo.mipCount == ~0u)
		? vkImageWrapper->GetMipLevels()
		: createInfo.mipCount;
	layerCount = (createInfo.layerCount == ~0u)
		? vkImageWrapper->GetArrayLayers()
		: createInfo.layerCount;
	auto imageUsage = vkImageWrapper->GetImageUsage();
	auto imageDimension = vkImageWrapper->GetImageDimension();

	VkImage vkImage = vkImageWrapper->GetNativeImage();
	VkFormat vkFormat = TranslateFormatToVulkan(format);

	std::string displayName = "ImageView";
	
	if (imageUsage.Test(ImageUsageFlags::Cubemap)) {
		if (layerCount > 6) {
			imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
		}
		else {
			imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_CUBE;
		}
	}
	else {
		switch (imageDimension) {
		case GraphicsAPI::ImageDimension::Dimension1D:
			if (layerCount > 1) {
				imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_1D_ARRAY;
			}
			else {
				imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_1D;
			}
			break;
		case GraphicsAPI::ImageDimension::Dimension2D:
			if (layerCount > 1) {
				imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_2D_ARRAY;
			}
			else {
				imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_2D;
			}
			break;
		case GraphicsAPI::ImageDimension::Dimension3D:
			imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_3D;
			break;
		case GraphicsAPI::ImageDimension::Invalid:
			imageViewType = VkImageViewType::VK_IMAGE_VIEW_TYPE_MAX_ENUM;
			break;
		}
	}

	VkImageViewCreateInfo viewInfo{
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.image = vkImage,
		.viewType = imageViewType,
		.format = vkFormat,
		.subresourceRange{
			.aspectMask = aspect,
			.baseMipLevel = baseMip,
			.levelCount = mipCount,
			.baseArrayLayer = baseLayer,
			.layerCount = layerCount
		}
	};

	if (vkCreateImageView(Vulkan::Core::Get().GetDevice(), &viewInfo, nullptr,  &imageView) != VK_SUCCESS) {
		GPRINT_FATAL(Grindstone::LogSource::GraphicsAPI,
					 "failed to create texture image view!");
	}

	if (!displayName.empty()) {
		std::string imageViewDebugName = displayName + " View";
		Vulkan::Core& vulkanCore = Vulkan::Core::Get();
		vulkanCore.NameObject(VK_OBJECT_TYPE_IMAGE_VIEW, imageView, imageViewDebugName.c_str());
	} else {
		GPRINT_WARN(LogSource::GraphicsAPI, "Unnamed image!");
	}
}

void Grindstone::GraphicsAPI::Vulkan::ImageView::UpdateImageView() {
	if (imageView != nullptr) {
		VkDevice device = Vulkan::Core::Get().GetDevice();
		vkDestroyImageView(device, imageView, nullptr);
		imageView = nullptr;
	}
	
	Grindstone::GraphicsAPI::Vulkan::Image* vkImageWrapper = static_cast<GraphicsAPI::Vulkan::Image*>(image);
	VkImage vkImage = vkImageWrapper->GetNativeImage();
	VkFormat vkFormat = TranslateFormatToVulkan(format);

	VkImageViewCreateInfo viewInfo{
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.image = vkImage,
		.viewType = imageViewType,
		.format = vkFormat,
		.subresourceRange{
			.aspectMask = aspect,
			.baseMipLevel = baseMip,
			.levelCount = mipCount,
			.baseArrayLayer = baseLayer,
			.layerCount = layerCount
		}
	};
	
	if (vkCreateImageView(Vulkan::Core::Get().GetDevice(), &viewInfo, nullptr,  &imageView) != VK_SUCCESS) {
		GPRINT_FATAL(Grindstone::LogSource::GraphicsAPI,
					 "failed to create texture image view!");
	}

	if (!image->GetDisplayName().empty()) {
		std::string imageViewDebugName = std::string(image->GetDisplayName()) + " View";
		Vulkan::Core& vulkanCore = Vulkan::Core::Get();
		vulkanCore.NameObject(VK_OBJECT_TYPE_IMAGE_VIEW, imageView, imageViewDebugName.c_str());
	} else {
		GPRINT_WARN(LogSource::GraphicsAPI, "Unnamed image!");
	}
}

VkImageView Grindstone::GraphicsAPI::Vulkan::ImageView::GetNativeImageView() const {
	return imageView;
}

VkImageAspectFlags Grindstone::GraphicsAPI::Vulkan::ImageView::GetAspect() const {
	return aspect;
}

Vulkan::ImageView::~ImageView() {
	VkDevice device = Vulkan::Core::Get().GetDevice();
	vkDestroyImageView(device, imageView, nullptr);
	imageView = nullptr;
}

Vulkan::Image::Image(VkImage image, VkFormat format, const char* debugName) :
	GraphicsAPI::Image(debugName, 1, 1, 1, 1, 1, 1, ImageDimension::Dimension2D, TranslateFormatFromVulkan(format), ImageUsageFlags::Sampled, MemoryUsage::GPUOnly),
	aspect(GraphicsAPI::GetFormatDepthStencilType(this->format) == GraphicsAPI::FormatDepthStencilType::NotDepthStencil ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT) {
	UpdateNativeImage(image, format);

	Vulkan::Core::Get().NameObject(VK_OBJECT_TYPE_IMAGE, image, displayName.c_str());
}

Vulkan::Image::Image(const CreateInfo& createInfo) :
	GraphicsAPI::Image(
		createInfo.debugName,
		createInfo.width,
		createInfo.height,
		createInfo.depth,
		createInfo.mipLevels,
		createInfo.arrayLayers,
		1u, // maxImageSize
		createInfo.imageDimensions,
		createInfo.format,
		createInfo.imageUsage,
		createInfo.memoryUsage
	) {
	Create();

	bool hasInitialData = createInfo.initialData != nullptr && createInfo.initialDataSize > 0;
	if (hasInitialData) {
		UploadData(createInfo.initialData, createInfo.initialDataSize);

		if (imageUsage.Test(ImageUsageFlags::GenerateMipmaps) && (aspect & VK_IMAGE_ASPECT_COLOR_BIT)) {
			VkCommandBuffer commandBuffer = BeginSingleTimeCommands("Generate Mipmaps Command Buffer");
			GenerateMipmaps(commandBuffer, image);
			EndSingleTimeCommands(commandBuffer);
		}
	}

	if (imageUsage.Test(ImageUsageFlags::Sampled)) {
		TransitionImageLayout(
			image,
			aspect,
			hasInitialData
				? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
				: VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			mipLevels,
			arrayLayers
		);
	}
}

void Vulkan::Image::Create() {
	FormatDepthStencilType type = GetFormatDepthStencilType(format);

	if (imageUsage.Test(ImageUsageFlags::DepthStencil)) {
		// TODO: For renderpasses, a DepthStencil ImageView requires both bits, but for sampled images, the ImageView requires only one.
		// How can we go about fixing this issue?
		switch (type) {
		case FormatDepthStencilType::DepthStencil:
			aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
			break;
		case FormatDepthStencilType::Stencil:
			aspect = VK_IMAGE_ASPECT_STENCIL_BIT;
			break;
		case FormatDepthStencilType::Depth:
			aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
			break;
		}
	}
	else {
		aspect = VK_IMAGE_ASPECT_COLOR_BIT;
	}

	this->CreateImage();

	if (!displayName.empty()) {
		std::string imageMemoryDebugName = displayName + " Memory";
		Vulkan::Core& vulkanCore = Vulkan::Core::Get();
		vulkanCore.NameObject(VK_OBJECT_TYPE_IMAGE, image, displayName.c_str());
		vulkanCore.NameObject(VK_OBJECT_TYPE_DEVICE_MEMORY, imageMemory, imageMemoryDebugName.c_str());
	}
	else {
		GPRINT_WARN(LogSource::GraphicsAPI, "Unnamed image!");
	}
}

void Vulkan::Image::UpdateNativeImage(VkImage newImage, VkFormat newFormat) {
	image = newImage;
	vkFormat = newFormat;
}

void Vulkan::Image::GenerateMipmaps(VkCommandBuffer commandBuffer, VkImage newImage) {
	VkPhysicalDevice physicalDevice = Vulkan::Core::Get().GetPhysicalDevice();

	// Check if image format supports linear blitting
	VkFormatProperties formatProperties;
	vkGetPhysicalDeviceFormatProperties(physicalDevice, vkFormat, &formatProperties);
	if (!(formatProperties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) {
		GPRINT_FATAL(LogSource::GraphicsAPI, "texture image format does not support linear blitting!");
	}

	int32_t mipWidth = width;
	int32_t mipHeight = height;
	int32_t mipDepth = depth;

	VkImageMemoryBarrier barrier{
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = newImage,
		.subresourceRange{
			.aspectMask = aspect,
			.levelCount = 1,
			.layerCount = 1,
		}
	};

	for (uint32_t mipIndex = 1; mipIndex < mipLevels; ++mipIndex) {
		for (uint32_t arraylayerIndex = 0; arraylayerIndex < arrayLayers; ++arraylayerIndex) {
			barrier.subresourceRange.baseMipLevel = mipIndex - 1;
			barrier.subresourceRange.baseArrayLayer = arraylayerIndex;
			barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
			barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

			vkCmdPipelineBarrier(
				commandBuffer,
				VK_PIPELINE_STAGE_TRANSFER_BIT,
				VK_PIPELINE_STAGE_TRANSFER_BIT,
				0,
				0, nullptr,
				0, nullptr,
				1, &barrier
			);

			VkImageBlit blit{};
			blit.srcOffsets[0] = { 0, 0, 0 };
			blit.srcOffsets[1] = { mipWidth, mipHeight, mipDepth };
			blit.srcSubresource.aspectMask = aspect;
			blit.srcSubresource.mipLevel = mipIndex - 1;
			blit.srcSubresource.baseArrayLayer = arraylayerIndex;
			blit.srcSubresource.layerCount = 1;

			blit.dstOffsets[0] = { 0, 0, 0 };
			blit.dstOffsets[1] = {
				mipWidth > 1 ? mipWidth >> 1 : 1,
				mipHeight > 1 ? mipHeight >> 1 : 1,
				mipDepth > 1 ? mipDepth >> 1 : 1
			};
			blit.dstSubresource.aspectMask = aspect;
			blit.dstSubresource.mipLevel = mipIndex;
			blit.dstSubresource.baseArrayLayer = arraylayerIndex;
			blit.dstSubresource.layerCount = 1;

			vkCmdBlitImage(commandBuffer,
				image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				1, &blit,
				VK_FILTER_LINEAR);

			barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
			barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
			barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
			barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

			vkCmdPipelineBarrier(
				commandBuffer,
				VK_PIPELINE_STAGE_TRANSFER_BIT,
				VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
				0,
				0, nullptr,
				0, nullptr,
				1, &barrier
			);

			mipWidth = mipWidth > 1;
			mipHeight /= 2;
			mipHeight /= 2;
		}
	}

	barrier.subresourceRange.aspectMask = aspect;
	barrier.subresourceRange.baseMipLevel = 0;
	barrier.subresourceRange.levelCount = mipLevels;
	barrier.subresourceRange.baseArrayLayer = 0;
	barrier.subresourceRange.layerCount = arrayLayers;
	barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0,
		0, nullptr,
		0, nullptr,
		1, &barrier
	);

	EndSingleTimeCommands(commandBuffer);
}

void Vulkan::Image::Resize(uint32_t newWidth, uint32_t newHeight) {
	width = newWidth;
	height = newHeight;

	VkDevice device = Vulkan::Core::Get().GetDevice();
	if (image == nullptr) {
		vkDestroyImage(device, image, nullptr);
		image = nullptr;
	}

	if (imageMemory == nullptr) {
		vkFreeMemory(device, imageMemory, nullptr);
		imageMemory = nullptr;
	}
	Create();
}

Vulkan::Image::~Image() {
	VkDevice device = Vulkan::Core::Get().GetDevice();
	if (image == nullptr) {
		vkDestroyImage(device, image, nullptr);
		image = nullptr;
	}

	if (imageMemory == nullptr) {
		vkFreeMemory(device, imageMemory, nullptr);
		imageMemory = nullptr;
	}
}

void Vulkan::Image::CreateImage() {
	vkFormat = TranslateFormatToVulkan(format);

	VkImageCreateFlags createFlags = 0;
	if (imageUsage.Test(ImageUsageFlags::Cubemap)) {
		createFlags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
	}

	VkImageUsageFlags usageFlags = 0;
	if (imageUsage.Test(ImageUsageFlags::TransferDst)) {
		usageFlags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	}
	if (imageUsage.Test(ImageUsageFlags::TransferSrc)) {
		usageFlags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	}
	if (imageUsage.Test(ImageUsageFlags::Sampled)) {
		usageFlags |= VK_IMAGE_USAGE_SAMPLED_BIT;
	}
	if (imageUsage.Test(ImageUsageFlags::Storage)) {
		usageFlags |= VK_IMAGE_USAGE_STORAGE_BIT;
	}
	if (imageUsage.Test(ImageUsageFlags::RenderTarget)) {
		usageFlags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	}
	if (imageUsage.Test(ImageUsageFlags::DepthStencil)) {
		usageFlags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
	}

	VkMemoryPropertyFlags vkMemoryProperties = TranslateMemoryUsageToVulkan(memoryUsage);

	VkImageTiling tiling = (memoryUsage == GraphicsAPI::MemoryUsage::GPUOnly)
		? VK_IMAGE_TILING_OPTIMAL
		: VK_IMAGE_TILING_LINEAR;

	maxImageSize = Vulkan::CreateImage(
		width,
		height,
		depth,
		mipLevels,
		arrayLayers,
		vkFormat,
		tiling,
		usageFlags,
		vkMemoryProperties,
		image,
		imageMemory,
		createFlags
	);

	if (imageUsage.Test(ImageUsageFlags::Storage)) {
		TransitionImageLayout(
			image,
			aspect,
			VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_GENERAL,
			mipLevels,
			arrayLayers
		);
	}
}

void Vulkan::Image::UploadData(const char* data, uint64_t dataSize) {
	VkDevice device = Vulkan::Core::Get().GetDevice();

	VkBuffer stagingBuffer;
	VkDeviceMemory stagingBufferMemory;
	CreateBuffer(
		displayName.c_str(),
		dataSize,
		VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		stagingBuffer,
		stagingBufferMemory
	);

	void* mappedData;
	vkMapMemory(device, stagingBufferMemory, 0, dataSize, 0, &mappedData);
	memcpy(mappedData, data, static_cast<size_t>(dataSize));
	vkUnmapMemory(device, stagingBufferMemory);

	TransitionImageLayout(
		image,
		aspect,
		VK_IMAGE_LAYOUT_UNDEFINED,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		mipLevels,
		arrayLayers
	);

	bool isCompressedFormat = IsFormatCompressed(format);
	uint64_t blockSize = GetCompressedFormatBlockSize(format);
	uint64_t pixelSize = GetFormatBytesPerPixel(format);

	std::string cmdBufferDebugName = std::format("{} Upload Command Buffer", displayName.c_str());
	VkCommandBuffer commandBuffer = BeginSingleTimeCommands(cmdBufferDebugName.c_str());
	uint64_t offset = 0;

	std::vector<VkBufferImageCopy> regions;
	regions.reserve(static_cast<size_t>(mipLevels) * static_cast<size_t>(arrayLayers));

	for (uint32_t layerIndex = 0; layerIndex < arrayLayers; ++layerIndex) {
		uint64_t mipWidth = width;
		uint64_t mipHeight = height;

		for (uint32_t mipIndex = 0; mipIndex < mipLevels; ++mipIndex) {
			VkBufferImageCopy& region = regions.emplace_back();
			region.bufferOffset = offset;
			region.bufferRowLength = 0;
			region.imageSubresource.baseArrayLayer = layerIndex;
			region.imageSubresource.aspectMask = aspect;
			region.imageSubresource.mipLevel = mipIndex;
			region.imageSubresource.layerCount = 1;
			region.imageExtent.width = static_cast<uint32_t>(mipWidth);
			region.imageExtent.height = static_cast<uint32_t>(mipHeight);
			region.imageExtent.depth = 1;

			uint64_t mipSize = isCompressedFormat
				? ((mipWidth + 3) / 4) * ((mipHeight + 3) / 4) * blockSize
				: mipWidth * mipHeight * pixelSize;


			offset += mipSize;

			mipWidth = mipWidth >> 1;
			if (mipWidth < 1) {
				mipWidth = 1;
			}

			mipHeight = mipHeight >> 1;
			if (mipHeight < 1) {
				mipHeight = 1;
			}
		}
	}

	GS_ASSERT_ENGINE(offset <= dataSize);

	vkCmdCopyBufferToImage(
		commandBuffer,
		stagingBuffer,
		image,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		static_cast<uint32_t>(regions.size()),
		regions.data()
	);

	EndSingleTimeCommands(commandBuffer);
	
	vkDestroyBuffer(device, stagingBuffer, nullptr);
	vkFreeMemory(device, stagingBufferMemory, nullptr);
}

void Vulkan::Image::UploadDataRegions(void* buffer, size_t bufferSize, ImageRegion* regions, uint32_t regionCount) {
	VkDevice device = Vulkan::Core::Get().GetDevice();

	VkBuffer stagingBuffer;
	VkDeviceMemory stagingBufferMemory;
	CreateBuffer(
		displayName.c_str(),
		bufferSize,
		VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		stagingBuffer,
		stagingBufferMemory
	);

	void* mappedData;
	vkMapMemory(device, stagingBufferMemory, 0, bufferSize, 0, &mappedData);
	memcpy(mappedData, buffer, static_cast<size_t>(bufferSize));
	vkUnmapMemory(device, stagingBufferMemory);

	std::string cmdBufferDebugName = std::format("{} Upload Regions Command Buffer", displayName.c_str());
	VkCommandBuffer commandBuffer = BeginSingleTimeCommands(cmdBufferDebugName.c_str());

	VkImageMemoryBarrier preCopyBarrier = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.srcAccessMask = VK_ACCESS_NONE,
		.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
		.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = image,
		.subresourceRange = {
			.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
			.baseMipLevel = 0,
			.levelCount = mipLevels,
			.baseArrayLayer = 0,
			.layerCount = 1,
		},
	};

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		0,
		0, nullptr,
		0, nullptr,
		1, &preCopyBarrier
	);

	std::vector<VkBufferImageCopy> vkRegions;
	vkRegions.reserve(static_cast<size_t>(regionCount));

	for (uint32_t regionIndex = 0; regionIndex < regionCount; ++regionIndex) {
		Image::ImageRegion& srcRegion = regions[regionIndex];
		vkRegions.emplace_back(
			VkBufferImageCopy{
				.bufferOffset = srcRegion.bufferOffset,
				.bufferRowLength = srcRegion.bufferRowLength,
				.bufferImageHeight = srcRegion.bufferImageHeight,
				.imageSubresource = {
					.aspectMask = aspect,
					.mipLevel = srcRegion.mipLevel,
					.baseArrayLayer = srcRegion.baseArrayLayer,
					.layerCount = srcRegion.arrayLayerCount,
				},
				.imageOffset = {
					.x = srcRegion.x,
					.y = srcRegion.y,
					.z = srcRegion.z
				},
				.imageExtent = {
					.width = srcRegion.width,
					.height = srcRegion.height,
					.depth = srcRegion.depth
				},
			}
		);
	}

	vkCmdCopyBufferToImage(
		commandBuffer,
		stagingBuffer,
		image,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		regionCount,
		vkRegions.data()
	);

	VkImageMemoryBarrier postCopyBarrier = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
		.dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
		.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = image,
		.subresourceRange = {
			.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
			.baseMipLevel = 0,
			.levelCount = mipLevels,
			.baseArrayLayer = 0,
			.layerCount = 1,
		},
	};

	vkCmdPipelineBarrier(
		commandBuffer,
		VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0,
		0, nullptr,
		0, nullptr,
		1, &postCopyBarrier
	);

	EndSingleTimeCommands(commandBuffer);

	vkDestroyBuffer(device, stagingBuffer, nullptr);
	vkFreeMemory(device, stagingBufferMemory, nullptr);
}

void* Vulkan::Image::MapMemory(uint64_t dataSize, uint64_t dataOffset) {
	void* mappedData;

	if (dataSize == Image::MAPPED_MEMORY_ENTIRE_BUFFER) {
		dataSize = VK_WHOLE_SIZE;
	}

	VkDevice device = Vulkan::Core::Get().GetDevice();
	VkResult result = vkMapMemory(device, imageMemory, dataOffset, dataSize, 0, &mappedData);
	return result == VkResult::VK_SUCCESS
		? mappedData
		: nullptr;
}

void Vulkan::Image::UnmapMemory() {
	VkDevice device = Vulkan::Core::Get().GetDevice();
	vkFreeMemory(device, imageMemory, nullptr);
}

Grindstone::Buffer Vulkan::Image::ReadbackMemory() {
	VkDevice device = Vulkan::Core::Get().GetDevice();

	VkBuffer stagingBuffer;
	VkDeviceMemory stagingBufferMemory;
	CreateBuffer(
		displayName.c_str(),
		maxImageSize,
		VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		stagingBuffer,
		stagingBufferMemory
	);

	std::string cmdBufferDebugName = std::format("{} Readback Command Buffer", displayName.c_str());
	VkCommandBuffer commandBuffer = BeginSingleTimeCommands(cmdBufferDebugName.c_str());

	TransitionImageLayout(
		image,
		aspect,
		VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		mipLevels,
		arrayLayers
	);

	uint32_t regionCount = 1u;
	VkBufferImageCopy region{
		.bufferOffset = 0u,
		.bufferRowLength = 0u,
		.bufferImageHeight = 0u,
		.imageSubresource = {
			.aspectMask = aspect,
			.mipLevel = 0u,
			.baseArrayLayer = 0u,
			.layerCount = 1u
		},
		.imageOffset = {0, 0, 0},
		.imageExtent = {width, height, depth}
	};

	vkCmdCopyImageToBuffer(commandBuffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stagingBuffer, regionCount, &region);

	EndSingleTimeCommands(commandBuffer);

	Grindstone::Buffer buffer(maxImageSize);
	void* mappedData;
	vkMapMemory(device, stagingBufferMemory, 0, maxImageSize, 0, &mappedData);
	memcpy(buffer.Get(), mappedData, static_cast<size_t>(maxImageSize));
	vkUnmapMemory(device, stagingBufferMemory);

	vkDestroyBuffer(device, stagingBuffer, nullptr);
	vkFreeMemory(device, stagingBufferMemory, nullptr);
	return buffer;
}

VkImage Vulkan::Image::GetNativeImage() const {
	return image;
}

uint32_t Vulkan::Image::GetWidth() const {
	return width;
}

uint32_t Vulkan::Image::GetHeight() const {
	return height;
}

uint32_t Vulkan::Image::GetDepth() const {
	return depth;
}

uint32_t Vulkan::Image::GetMipLevels() const {
	return mipLevels;
}

uint32_t Vulkan::Image::GetArrayLayers() const {
	return arrayLayers;
}

VkImageAspectFlags Vulkan::Image::GetAspect() const {
	return aspect;
}
