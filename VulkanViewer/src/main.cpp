#include "document.h"
#include "properties.h"
#include "renderer.h"
#include "scene.h"
#include "ui.h"

#include <imgui_impl_glfw.h>

#include <clocale>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace
{
	void dumpProperties(const std::vector<PropertyNode>& vecNodes, int iLevel)
	{
		for (const auto& node : vecNodes) {
			std::cout << std::string(iLevel * 2, ' ') << node.name << " = " << node.value << '\n';
			dumpProperties(node.children, iLevel + 1);
		}
	}

	void dumpTree(const TreeNode& node, int iLevel)
	{
		std::cout << std::string(iLevel * 2, ' ') << node.label << '\n';

		if (node.instance != nullptr && node.instance->hasGeometry() && !node.geometryOnly) {
			std::cout << "--- attributes\n";
			dumpProperties(getInstanceAttributes(node.sdaiInstance, false), iLevel + 1);
			std::cout << "--- properties\n";
			dumpProperties(getInstanceProperties(node.model, node.sdaiInstance), iLevel + 1);
		}

		// STEP properties belong to the product, not to its representation items
		if (node.instance != nullptr && node.model->getAP() == enumAP::STEP && !node.instance->hasGeometry()) {
			dumpProperties(getInstanceProperties(node.model, node.sdaiInstance), iLevel + 1);
		}

		for (const auto& pChild : node.children) {
			dumpTree(*pChild, iLevel + 1);
		}
	}

	// Loads the models and prints trees and properties; does not need a display
	int dump(const std::vector<fs::path>& vecPaths)
	{
		Document document;
		const auto vecFailed = document.open(vecPaths);
		for (const auto& strFile : vecFailed) {
			std::cerr << "Failed to load: " << strFile << std::endl;
		}

		Scene scene;
		scene.build(document.models());

		std::cout << "models=" << document.models().size() << " triangles=" << scene.trianglesCount() << '\n';
		for (const auto& pModelNode : document.root().children) {
			dumpTree(*pModelNode, 0);
		}

		return vecFailed.empty() ? 0 : 1;
	}

	void loadFont()
	{
		ImGuiIO& io = ImGui::GetIO();
		for (const char* szFont : {
			"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
			"/usr/share/fonts/dejavu/DejaVuSans.ttf",
			"C:/Windows/Fonts/segoeui.ttf" }) {
			std::error_code error;
			if (fs::exists(szFont, error)) {
				static const ImWchar RANGES[] = { 0x20, 0x024F, 0x0370, 0x03FF, 0x0400, 0x052F, 0x2000, 0x22FF, 0 };
				io.Fonts->AddFontFromFileTTF(szFont, 15.f, nullptr, RANGES);
				return;
			}
		}
	}

	int run(const std::vector<fs::path>& vecPaths, bool bValidation)
	{
		glfwSetErrorCallback([](int, const char* szError) { std::cerr << "GLFW: " << szError << std::endl; });
		if (!glfwInit()) {
			return 1;
		}

		glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
		GLFWwindow* pWindow = glfwCreateWindow(1440, 860, "Vulkan IFC/STEP Viewer", nullptr, nullptr);
		if (pWindow == nullptr) {
			glfwTerminate();
			return 1;
		}

		std::vector<fs::path> vecDropped;
		glfwSetWindowUserPointer(pWindow, &vecDropped);
		glfwSetDropCallback(pWindow, [](GLFWwindow* pTarget, int iCount, const char** ppPaths) {
			auto pDropped = static_cast<std::vector<fs::path>*>(glfwGetWindowUserPointer(pTarget));
			for (int i = 0; i < iCount; i++) {
				pDropped->push_back(fs::u8path(ppPaths[i]));
			}
		});

		ImGui::CreateContext();
		ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
		ImGui::GetIO().IniFilename = nullptr;
		ImGui::StyleColorsLight();
		ImGui::GetStyle().FrameBorderSize = 1.f;
		loadFont();

		{
			Document document;
			Scene scene;
			Renderer renderer;

			ImGui_ImplGlfw_InitForVulkan(pWindow, true);
			renderer.init(pWindow, bValidation);

			UI ui(document, renderer, scene);
			ui.open(vecPaths);

			while (!glfwWindowShouldClose(pWindow)) {
				glfwWaitEventsTimeout(0.05);

				if (!vecDropped.empty()) {
					ui.open(vecDropped);
					vecDropped.clear();
				}

				renderer.newFrame();
				ImGui_ImplGlfw_NewFrame();
				ImGui::NewFrame();
				ui.draw();
				ImGui::Render();
				renderer.present(scene, ImGui::GetDrawData());
			}

			renderer.shutdown();
			ImGui_ImplGlfw_Shutdown();
		}

		ImGui::DestroyContext();
		glfwDestroyWindow(pWindow);
		glfwTerminate();

		return 0;
	}
}

int main(int argc, char** argv)
{
	std::setlocale(LC_CTYPE, "");

	bool bDump = false;
	bool bValidation = false;
	std::vector<fs::path> vecPaths;
	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--dump") == 0) {
			bDump = true;
		}
		else if (std::strcmp(argv[i], "--validation") == 0) {
			bValidation = true;
		}
		else if (std::strcmp(argv[i], "--help") == 0) {
			std::cout << "Usage: VulkanViewer [--validation] [--dump] [file.ifc|file.stp|file.step|file.ifczip|file.stpz]...\n";
			return 0;
		}
		else {
			vecPaths.push_back(fs::path(argv[i]));
		}
	}

	try {
		return bDump ? dump(vecPaths) : run(vecPaths, bValidation);
	}
	catch (const std::exception& error) {
		std::cerr << error.what() << std::endl;
		return 1;
	}
}
