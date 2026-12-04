#include <EngineCore/Utils/MemoryAllocator.hpp>

#include <Common/Profiling.hpp>
#include <Common/Window/GlfwWindow.hpp>

#include "WindowManager.hpp"

using namespace Grindstone::Memory;

Grindstone::WindowManager::~WindowManager() {
	for (Window* window : windows) {
		AllocatorCore::Free(window);
	}

	windows.clear();
}

Grindstone::Window* Grindstone::WindowManager::Create(Grindstone::Window::CreateInfo& createInfo) {
/*
#if defined(_WIN32)
	Grindstone::Win32Window *win = Grindstone::Memory::AllocatorCore::Allocate<Grindstone::Win32Window>();
#elif defined(__linux__)
	Grindstone::X11Window *win = Grindstone::Memory::AllocatorCore::Allocate<Grindstone::X11Window>();
#else
#endif
*/
	Grindstone::GlfwWindow* win = AllocatorCore::Allocate<Grindstone::GlfwWindow>();

	if (win->Initialize(createInfo)) {
		windows.push_back(win);
		return win;
	}
	else {
		AllocatorCore::Free(win);
		return nullptr;
	}
}

Grindstone::Window* Grindstone::WindowManager::GetWindowByIndex(unsigned int i) {
	return windows[i];
}

unsigned int Grindstone::WindowManager::GetNumWindows() {
	return (unsigned int)windows.size();
}

void Grindstone::WindowManager::CloseWindow(Grindstone::Window* window) {
	window->Close();

	for (size_t i = 0; i < windows.size(); ++i) {
		if (windows[i] == window) {
			windows.erase(windows.begin() + i);
		}
	}
}

void Grindstone::WindowManager::UpdateWindows() {
	GRIND_PROFILE_FUNC();
	for (auto window : windows) {
		window->ImmediateSwapBuffers();
		window->HandleEvents();
	}
}

bool Grindstone::WindowManager::AreAllWindowsClosed() {
	return windows.empty();
}
