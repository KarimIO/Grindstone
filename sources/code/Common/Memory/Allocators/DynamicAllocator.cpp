#include <cstdarg>
#include <limits>
#include <string.h>

#include <Common/Logger.hpp>
#include <algorithm>
#include <malloc.h>

#include <Common/Assert.hpp>
#include <Common/Logging.hpp>
#include "DynamicAllocator.hpp"

using namespace Grindstone::Memory::Allocators;

constexpr size_t allocationHeaderSize = sizeof(DynamicAllocator::AllocationHeader);
constexpr size_t freeHeaderSize = sizeof(DynamicAllocator::FreeHeader);

static constexpr size_t minBlockSize = std::max(sizeof(DynamicAllocator::FreeHeader), sizeof(DynamicAllocator::AllocationHeader) + 1);
static constexpr size_t maxMetadataAlignment = std::max(alignof(DynamicAllocator::FreeHeader), alignof(DynamicAllocator::AllocationHeader));

static void FreeListInsert(DynamicAllocator::FreeHeader*& head, DynamicAllocator::FreeHeader* previousNode, DynamicAllocator::FreeHeader* newNode) {
	if (previousNode == nullptr) {
		// Is the first node
		if (head != nullptr) {
			// The list has more elements
			newNode->nextFreeBlock = head;
		}
		else {
			newNode->nextFreeBlock = nullptr;
		}
		head = newNode;
	}
	else {
		if (previousNode->nextFreeBlock == nullptr) {
			// Is the last node
			previousNode->nextFreeBlock = newNode;
			newNode->nextFreeBlock = nullptr;
		}
		else {
			// Is a middle node
			newNode->nextFreeBlock = previousNode->nextFreeBlock;
			previousNode->nextFreeBlock = newNode;
		}
	}
}

static void FreeListRemove(DynamicAllocator::FreeHeader*& head, DynamicAllocator::FreeHeader* previousNode, DynamicAllocator::FreeHeader* deleteNode) {
	if (previousNode == nullptr) {
		if (deleteNode->nextFreeBlock == nullptr) {
			head = nullptr;
		}
		else {
			head = deleteNode->nextFreeBlock;
		}
	}
	else {
		previousNode->nextFreeBlock = deleteNode->nextFreeBlock;
	}
}

static size_t CalculatePadding(size_t baseAddress, size_t alignment) {
	const size_t remainder = baseAddress % alignment;
	return remainder == 0 ? 0 : alignment - remainder;
}

static size_t CalculatePaddingWithHeader(size_t baseAddress, size_t alignment, size_t headerSize) {
	size_t padding = CalculatePadding(baseAddress, alignment);
	size_t neededSpace = headerSize;

	if (padding < neededSpace) {
		// Find next aligned address
		neededSpace -= padding;

		if (neededSpace % alignment > 0) {
			padding += alignment * (1 + (neededSpace / alignment));
		}
		else {
			padding += alignment * (neededSpace / alignment);
		}
	}

	return padding;
}

static void FindBlockFromFreelistFirst(DynamicAllocator::FreeHeader* head, size_t size, size_t alignment, size_t& padding, DynamicAllocator::FreeHeader*& nodeFound, DynamicAllocator::FreeHeader*& nodeFoundPrevious) {
	nodeFound = head;
	nodeFoundPrevious = nullptr;

	while (nodeFound != nullptr) {
		padding = CalculatePaddingWithHeader(reinterpret_cast<size_t>(nodeFound), alignment, allocationHeaderSize);
		size_t requiredSpace = size + padding;
		if (nodeFound->blockSize >= requiredSpace) {
			break;
		}

		nodeFoundPrevious = nodeFound;
		nodeFound = nodeFound->nextFreeBlock;
	}
}

static void FindBlockFromFreelistBest(DynamicAllocator::FreeHeader* head, size_t size, size_t alignment, size_t& bestPadding, DynamicAllocator::FreeHeader*& bestNodeFound, DynamicAllocator::FreeHeader*& bestNodeFoundPrevious) {
	size_t smallestSuitableBlockSize = std::numeric_limits<size_t>::max();
	size_t currentPadding = 0;
	DynamicAllocator::FreeHeader* node = head;
	DynamicAllocator::FreeHeader* previous = nullptr;
	bestNodeFound = nullptr;
	bestNodeFoundPrevious = nullptr;

	while (node != nullptr) {
		currentPadding = CalculatePaddingWithHeader(reinterpret_cast<size_t>(node), alignment, allocationHeaderSize);
		size_t requiredSpace = size + currentPadding;
		if (node->blockSize == requiredSpace) {
			bestPadding = currentPadding;
			bestNodeFound = node;
			bestNodeFoundPrevious = previous;
			break;
		}
		else if (node->blockSize > requiredSpace && (node->blockSize - requiredSpace) < smallestSuitableBlockSize) {
			smallestSuitableBlockSize = node->blockSize;
			bestPadding = currentPadding;
			bestNodeFound = node;
			bestNodeFoundPrevious = previous;
		}

		previous = node;
		node = node->nextFreeBlock;
	}
}

static void FindBlockFromFreelist(DynamicAllocator::SearchPolicy policy, DynamicAllocator::FreeHeader* head, size_t size, size_t alignment, size_t& bestPadding, DynamicAllocator::FreeHeader*& selectedNode, DynamicAllocator::FreeHeader*& previousNode) {
	if (policy == DynamicAllocator::SearchPolicy::FirstSearch) {
		FindBlockFromFreelistFirst(head, size, alignment, bestPadding, selectedNode, previousNode);
	}
	else if (policy == DynamicAllocator::SearchPolicy::BestSearch) {
		FindBlockFromFreelistBest(head, size, alignment, bestPadding, selectedNode, previousNode);
	}
	else {
		GPRINT_FATAL(Grindstone::LogSource::EngineCore, "Invalid search policy");
	}
}

void DynamicAllocator::InitializeImpl(void* ownedMemory, size_t size) {
	if (ownedMemory == nullptr) {
		return;
	}

	startMemory = ownedMemory;
	endMemory = static_cast<void*>(static_cast<char*>(ownedMemory) + size);

	deleterFn = [this](void* ptr) -> void {
		this->Free(ptr);
	};

	memset(startMemory, 0, size);
	firstFreeHeader = reinterpret_cast<FreeHeader*>(startMemory);
	usedSize = 0;
	peakSize = 0;
	totalMemorySize = size;
	hasAllocatedOwnMemory = false;

	firstFreeHeader->blockSize = size;
	firstFreeHeader->nextFreeBlock = nullptr;
}

void DynamicAllocator::Initialize(void* ownedMemory, size_t size) {
	hasAllocatedOwnMemory = false;
	InitializeImpl(ownedMemory, size);
}

bool DynamicAllocator::Initialize(size_t size) {
	void* newMemory = malloc(size);

	if (newMemory == nullptr) {
		return false;
	}

	hasAllocatedOwnMemory = true;
	InitializeImpl(newMemory, size);
	return true;
}

DynamicAllocator::~DynamicAllocator() {
#ifdef _DEBUG
	if (!nameMap.empty()) {
		std::string outputMsg;
		outputMsg.reserve(64 * (nameMap.size() + 1));
		outputMsg += "Allocator destroyed with leaked entries:\n";
		for (auto& v : nameMap) {
			outputMsg += std::format(" - {}\n", v.second);
		}
		GPRINT_WARN(LogSource::EngineCore, outputMsg.c_str());
	}
#endif

	if (startMemory && hasAllocatedOwnMemory) {
		free(startMemory);
		startMemory = nullptr;
	}
}

size_t DynamicAllocator::GetPeakSize() const {
	return peakSize;
}

size_t DynamicAllocator::GetUsedSize() const {
	return usedSize;
}

void* DynamicAllocator::GetMemory() const {
	return startMemory;
}

size_t DynamicAllocator::GetTotalMemorySize() const {
	return totalMemorySize;
}

static inline size_t AlignUp(size_t size, size_t align) {
	return (size + align - 1) & ~(align - 1);
}

void* DynamicAllocator::AllocateRaw(size_t size, size_t alignment, const char* debugName) {
	if (size == 0) {
		return nullptr;
	}

	size = std::max(size, sizeof(FreeHeader));

	DynamicAllocator::FreeHeader* previousNode = nullptr;
	DynamicAllocator::FreeHeader* selectedNode = nullptr;
	size_t padding = 0;
	FindBlockFromFreelist(searchPolicy, firstFreeHeader, size, alignment, padding, selectedNode, previousNode);

	if (selectedNode == nullptr) {
		return nullptr;
	}

	const std::size_t alignmentPadding = padding - allocationHeaderSize;
	std::size_t requiredSize = size + padding;
	requiredSize = AlignUp(requiredSize, alignof(DynamicAllocator::FreeHeader));

	const std::size_t rest = selectedNode->blockSize - requiredSize;

	if (rest > minBlockSize) {
		// We have to split the block into the data block and a free block of size 'rest'
		DynamicAllocator::FreeHeader* newFreeNode = (DynamicAllocator::FreeHeader*)((std::size_t)selectedNode + requiredSize);
		newFreeNode->blockSize = rest;
		FreeListInsert(firstFreeHeader, selectedNode, newFreeNode);

		GS_ASSERT(
			reinterpret_cast<uintptr_t>(newFreeNode) %
			alignof(FreeHeader) == 0
		);
	}
	else {
		// Absordb the rest of the block into the requiredSize
		requiredSize = selectedNode->blockSize;
	}

	FreeListRemove(firstFreeHeader, previousNode, selectedNode);

	const std::size_t headerAddress = (std::size_t)selectedNode + alignmentPadding;
	const std::size_t dataAddress = headerAddress + allocationHeaderSize;

	((DynamicAllocator::AllocationHeader*)headerAddress)->blockSize = requiredSize;
	((DynamicAllocator::AllocationHeader*)headerAddress)->padding = alignmentPadding;

	usedSize += requiredSize;
	peakSize = std::max(peakSize, usedSize);

	void* voidAddr = reinterpret_cast<void*>(dataAddress);

#ifdef _DEBUG
	strncpy_s(nameMap[voidAddr], debugName, DEBUG_NAME_SIZE - 1);
#endif

	return voidAddr;
}

static void Coalesce(DynamicAllocator::FreeHeader*& head, DynamicAllocator::FreeHeader* previousNode, DynamicAllocator::FreeHeader* freeNode) {
	if (freeNode->nextFreeBlock != nullptr && (std::size_t)freeNode + freeNode->blockSize == (std::size_t)freeNode->nextFreeBlock) {
		freeNode->blockSize += freeNode->nextFreeBlock->blockSize;
		FreeListRemove(head, freeNode, freeNode->nextFreeBlock);
	}

	if (previousNode != nullptr &&
		(std::size_t)previousNode + previousNode->blockSize == (std::size_t)freeNode) {
		previousNode->blockSize += freeNode->blockSize;
		FreeListRemove(head, previousNode, freeNode);
	}
}

static void FreeBlock(DynamicAllocator::FreeHeader*& firstFreeHeader, void* blockStart, size_t blockSize) {
	GS_ASSERT(reinterpret_cast<uintptr_t>(blockStart) % alignof(DynamicAllocator::FreeHeader) == 0);
	GS_ASSERT(blockSize >= sizeof(DynamicAllocator::FreeHeader));

	DynamicAllocator::FreeHeader* freeNode =
		static_cast<DynamicAllocator::FreeHeader*>(blockStart);
	freeNode->blockSize = blockSize;
	freeNode->nextFreeBlock = nullptr;

	// Address-ordered insert: find the last free node before freeNode
	DynamicAllocator::FreeHeader* prev = nullptr;
	DynamicAllocator::FreeHeader* it = firstFreeHeader;
	while (it != nullptr && it < freeNode) {
		prev = it;
		it = it->nextFreeBlock;
	}

	FreeListInsert(firstFreeHeader, prev, freeNode);
	Coalesce(firstFreeHeader, prev, freeNode);
}

void* DynamicAllocator::ReallocRaw(void* ptr, size_t newSize, size_t alignment, const char* debugName) {
	if (ptr == nullptr) {
		return AllocateRaw(newSize, alignment, debugName);
	}

	if (newSize == 0) {
		Free(ptr);
		return nullptr;
	}

	AllocationHeader* header = reinterpret_cast<AllocationHeader*>(reinterpret_cast<uintptr_t>(ptr) - allocationHeaderSize);

	const uintptr_t blockStart   = reinterpret_cast<uintptr_t>(header) - header->padding;
	const size_t    oldBlockSize = header->blockSize;
	const uintptr_t blockEnd     = blockStart + oldBlockSize;
	const size_t    prefix       = reinterpret_cast<uintptr_t>(ptr) - blockStart;
	const size_t    oldUsable    = oldBlockSize - prefix;

	// Total block size needed with the data address held fixed
	size_t needed = AlignUp(prefix + newSize, alignof(FreeHeader));
	needed = std::max(needed, sizeof(FreeHeader));   // Must be able to become a free node later

	// Shrink (or same size): Stay in place, give back the tail
	if (needed <= oldBlockSize) {
		const size_t rest = oldBlockSize - needed;
		if (rest > minBlockSize) {
			header->blockSize = needed;
			GS_ASSERT(rest <= usedSize);
			usedSize -= rest;
			FreeBlock(firstFreeHeader, reinterpret_cast<void*>(blockStart + needed), rest);
		}
		return ptr;
	}

	// Grow in place: Absorb the free block that directly follows
	FreeHeader* next = firstFreeHeader;
	FreeHeader* prev = nullptr;

	while (next != nullptr && reinterpret_cast<uintptr_t>(next) < blockEnd) {
		prev = next;
		next = next->nextFreeBlock;
	}

	if (next != nullptr && reinterpret_cast<uintptr_t>(next) == blockEnd) {
		const size_t combined = oldBlockSize + next->blockSize;
		if (combined >= needed) {
			FreeListRemove(firstFreeHeader, prev, next);

			size_t newBlockSize = combined;
			const size_t rest = combined - needed;
			if (rest > minBlockSize) {
				newBlockSize = needed;
				FreeBlock(firstFreeHeader, reinterpret_cast<void*>(blockStart + needed), rest);
			}
			header->blockSize = newBlockSize;
			usedSize += newBlockSize - oldBlockSize;
			peakSize = std::max(peakSize, usedSize);
			return ptr;
		}
	}

	// Fallback: allocate, copy, free
	void* newPtr = AllocateRaw(newSize, alignment, debugName);
	if (newPtr == nullptr) {
		return nullptr;	 // Old block is untouched, like std::realloc
	}

	std::memcpy(newPtr, ptr, std::min(oldUsable, newSize));
	Free(ptr);

#ifdef _DEBUG
	nameMap.erase(ptr);
	strncpy_s(nameMap[newPtr], debugName, DEBUG_NAME_SIZE - 1);
#endif

	return newPtr;
}

bool DynamicAllocator::Free(void* ptr) {
	if (ptr == nullptr) return false;

	auto* header = reinterpret_cast<AllocationHeader*>(
		reinterpret_cast<uintptr_t>(ptr) - allocationHeaderSize);

	const size_t blockSize = header->blockSize;
	const uintptr_t blockStart =
		reinterpret_cast<uintptr_t>(header) - header->padding;

#ifdef _DEBUG
	nameMap.erase(ptr);
#endif

	GS_ASSERT(blockSize <= usedSize);
	usedSize -= blockSize;
	FreeBlock(firstFreeHeader, reinterpret_cast<void*>(blockStart), blockSize);
	return true;
}

bool DynamicAllocator::IsEmpty() const {
	// A minimum of one header is always required!
	return usedSize == 0;
}
