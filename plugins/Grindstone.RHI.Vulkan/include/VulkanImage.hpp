#pragma once

#include <vulkan/vulkan.h>

#include <Common/Graphics/Image.hpp>

namespace Grindstone::GraphicsAPI::Vulkan {
	class ImageView : public Grindstone::GraphicsAPI::ImageView {
	public:
		ImageView(const ImageView::CreateInfo& createInfo);
		virtual ~ImageView();

		virtual void UpdateImageView() override;
		virtual VkImageView GetNativeImageView() const;
		VkImageAspectFlags GetAspect() const;

		VkImageViewType imageViewType;
		VkImageAspectFlags aspect;
		VkImageView imageView = nullptr;
	};

	class Image : public Grindstone::GraphicsAPI::Image {
	public:
		Image(VkImage image, VkFormat format, const char* debugName);
		Image(const CreateInfo& createInfo);
		void Create();
		virtual ~Image();
	public:
		virtual VkImage GetNativeImage() const;
		uint32_t GetWidth() const;
		uint32_t GetHeight() const;
		uint32_t GetDepth() const;
		uint32_t GetMipLevels() const;
		uint32_t GetArrayLayers() const;
		VkImageAspectFlags GetAspect() const;
		void UpdateNativeImage(VkImage image, VkFormat format);
		virtual void GenerateMipmaps(VkCommandBuffer cmd, VkImage image);
		virtual void Resize(uint32_t width, uint32_t height) override;
		virtual void UploadData(
			const char* data,
			uint64_t dataSize
		) override;
		virtual void UploadDataRegions(void* buffer, size_t bufferSize, ImageRegion* regions, uint32_t regionCount) override;
		virtual void* MapMemory(uint64_t dataSize = MAPPED_MEMORY_ENTIRE_BUFFER, uint64_t dataOffset = 0) override;
		virtual void UnmapMemory() override;
		virtual Grindstone::Buffer ReadbackMemory() override;
	private:
		void CreateImage();

		std::string imageName;
		VkImageAspectFlags aspect;
		VkDeviceMemory imageMemory = nullptr;
		VkImage image = nullptr;
		VkFormat vkFormat = VK_FORMAT_UNDEFINED;
	};
}
