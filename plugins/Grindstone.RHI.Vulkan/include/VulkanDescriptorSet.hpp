#pragma once

#include <vulkan/vulkan.h>
#include <Common/Graphics/DescriptorSet.hpp>

namespace Grindstone::GraphicsAPI::Vulkan {
	class DescriptorSetLayout;
	class DescriptorSet : public Grindstone::GraphicsAPI::DescriptorSet {
	public:
		DescriptorSet(const CreateInfo& createInfo);
		virtual ~DescriptorSet() override;

		virtual void ChangeBindings(const DescriptorSet::Binding* bindings, uint32_t bindingCount, uint32_t bindingOffset = 0) override;
		virtual VkDescriptorSet GetDescriptorSet() const;
	private:
		VkDescriptorSet descriptorSet = nullptr;
		const Vulkan::DescriptorSetLayout* layout = nullptr;
	};
}
