#include "ui.h"

#include <imgui_internal.h>

#include <algorithm>

namespace fs = std::filesystem;

namespace
{
	const char* const TREE_WINDOW = "Model Tree";
	const char* const PROPERTIES_WINDOW = "Properties";
	const char* const VIEW_WINDOW = "3D View";
	const int MAX_REFERENCE_DEPTH = 16;

	// Full display names contain all the attributes of an instance
	void textWithTooltip(const std::string& strText, const std::string& strTooltip)
	{
		ImGui::TextUnformatted(strText.c_str());
		if (!strTooltip.empty() && ImGui::IsItemHovered()) {
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(500.f);
			ImGui::TextUnformatted(strTooltip.c_str());
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}
}

UI::UI(Document& document, Renderer& renderer, Scene& scene)
	: m_document(document)
	, m_renderer(renderer)
	, m_scene(scene)
	, m_directory(fs::current_path())
{
}

void UI::open(const std::vector<fs::path>& vecPaths)
{
	if (!vecPaths.empty()) {
		m_vecPending = vecPaths;
		m_iPendingFrames = 0;
	}
}

void UI::load(const std::vector<fs::path>& vecPaths)
{
	resetSelection();
	m_vecFailed = m_document.open(vecPaths);
	sceneChanged();
	zoomToFit(false);
}

void UI::sceneChanged()
{
	m_scene.build(m_document.models());
	m_renderer.upload(m_scene);
	m_camera.sceneRadius = 1e-3f;
	const Box box = m_scene.bounds({});
	if (box.valid()) {
		m_camera.sceneRadius = glm::length(box.max - box.min) * 0.5f;
	}
}

void UI::resetSelection()
{
	m_pSelectedNode = nullptr;
	m_setReveal.clear();
	m_vecProperties.clear();
	m_vecAttributes.clear();
	m_mapReferences.clear();
	m_bPropertiesValid = false;
	m_document.controller().selectInstance(nullptr, nullptr);
}

void UI::select(TreeNode* pNode)
{
	m_pSelectedNode = pNode;
	m_document.controller().selectInstance(nullptr, pNode != nullptr ? pNode->instance : nullptr);
	m_bPropertiesValid = false;
}

void UI::zoomToFit(bool bSelection)
{
	std::vector<_instance*> vecInstances;
	if (bSelection) {
		vecInstances = m_document.controller().getSelectedInstances();
		if (vecInstances.empty()) {
			return;
		}
	}

	m_camera.fit(m_scene.bounds(vecInstances));
}

void UI::draw()
{
	const ImGuiID dockSpace = ImGui::DockSpaceOverViewport();
	if (!m_bLayout) {
		m_bLayout = true;

		ImGui::DockBuilderRemoveNode(dockSpace);
		ImGui::DockBuilderAddNode(dockSpace, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockSpace, ImGui::GetMainViewport()->WorkSize);

		ImGuiID left = 0, right = 0, center = dockSpace;
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.26f, &left, &center);
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.36f, &right, &center);
		ImGui::DockBuilderDockWindow(TREE_WINDOW, left);
		ImGui::DockBuilderDockWindow(PROPERTIES_WINDOW, right);
		ImGui::DockBuilderDockWindow(VIEW_WINDOW, center);
		ImGui::DockBuilderFinish(dockSpace);
	}

	drawMenu();
	drawOpenDialog();
	drawTree();
	drawView();
	drawProperties();

	if (!m_vecPending.empty()) {
		ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::Begin("##loading", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking);
		ImGui::Text("Loading %d file(s)...", (int)m_vecPending.size());
		ImGui::End();

		if (++m_iPendingFrames > 2) {
			std::vector<fs::path> vecPaths;
			vecPaths.swap(m_vecPending);
			load(vecPaths);
		}
	}
}

void UI::drawMenu()
{
	const ImGuiIO& io = ImGui::GetIO();
	if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false)) {
		m_bOpenDialog = true;
	}

	if (!ImGui::BeginMainMenuBar()) {
		return;
	}

	if (ImGui::BeginMenu("File")) {
		if (ImGui::MenuItem("Open...", "Ctrl+O")) {
			m_bOpenDialog = true;
		}
		if (ImGui::MenuItem("Close", nullptr, false, !m_document.models().empty())) {
			resetSelection();
			m_document.close();
			sceneChanged();
		}
		ImGui::EndMenu();
	}

	if (ImGui::BeginMenu("View")) {
		if (ImGui::MenuItem("Zoom to fit", "A")) {
			zoomToFit(false);
		}
		if (ImGui::MenuItem("Zoom to selection", "F")) {
			zoomToFit(true);
		}
		if (ImGui::MenuItem("Show default elements")) {
			m_document.showDefault();
		}
		ImGui::MenuItem("Face edges", nullptr, &m_bEdges);

		bool bFullDisplayName = m_document.controller().getFullDisplayName();
		if (ImGui::MenuItem("Full names in tree", nullptr, &bFullDisplayName)) {
			resetSelection();
			m_document.setFullDisplayName(bFullDisplayName);
		}
		if (ImGui::MenuItem("Calculate derived attributes", nullptr, &m_bDerivedAttributes)) {
			m_bPropertiesValid = false;
		}
		ImGui::EndMenu();
	}

	ImGui::EndMainMenuBar();
}

void UI::drawOpenDialog()
{
	if (m_bOpenDialog) {
		m_bOpenDialog = false;
		m_setFiles.clear();
		ImGui::OpenPopup("Open models");
	}

	ImGui::SetNextWindowSize(ImVec2(640.f, 460.f), ImGuiCond_Appearing);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal("Open models")) {
		return;
	}

	std::string strDirectory = pathToUtf8(m_directory);
	char szDirectory[2048];
	ImStrncpy(szDirectory, strDirectory.c_str(), sizeof(szDirectory));
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::InputText("##directory", szDirectory, sizeof(szDirectory), ImGuiInputTextFlags_EnterReturnsTrue)) {
		std::error_code error;
		fs::path path = fs::u8path(szDirectory);
		if (fs::is_directory(path, error)) {
			m_directory = path;
		}
	}

	std::vector<fs::path> vecDirectories;
	std::vector<fs::path> vecFiles;
	std::error_code error;
	for (fs::directory_iterator it(m_directory, fs::directory_options::skip_permission_denied, error), end;
		!error && it != end; it.increment(error)) {
		std::error_code entryError;
		if (it->is_directory(entryError)) {
			vecDirectories.push_back(it->path());
		}
		else if (Document::isSupported(it->path())) {
			vecFiles.push_back(it->path());
		}
	}
	std::sort(vecDirectories.begin(), vecDirectories.end());
	std::sort(vecFiles.begin(), vecFiles.end());

	bool bOpen = false;
	ImGui::BeginChild("##files", ImVec2(0.f, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders);
	if (ImGui::Selectable("..", false, ImGuiSelectableFlags_NoAutoClosePopups)) {
		m_directory = m_directory.parent_path();
	}
	for (const auto& path : vecDirectories) {
		const std::string strName = pathToUtf8(path.filename()) + "/";
		if (ImGui::Selectable(strName.c_str(), false, ImGuiSelectableFlags_NoAutoClosePopups)) {
			m_directory = path;
		}
	}
	for (const auto& path : vecFiles) {
		bool bSelected = m_setFiles.count(path) != 0;
		if (ImGui::Checkbox(pathToUtf8(path.filename()).c_str(), &bSelected)) {
			if (bSelected) {
				m_setFiles.insert(path);
			}
			else {
				m_setFiles.erase(path);
			}
		}
		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
			m_setFiles.insert(path);
			bOpen = true;
		}
	}
	ImGui::EndChild();

	ImGui::BeginDisabled(m_setFiles.empty());
	const std::string strOpen = "Open (" + std::to_string(m_setFiles.size()) + ")";
	bOpen |= ImGui::Button(strOpen.c_str());
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Select all")) {
		m_setFiles.insert(vecFiles.begin(), vecFiles.end());
	}
	ImGui::SameLine();
	const bool bCancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);

	if (bOpen) {
		open(std::vector<fs::path>(m_setFiles.begin(), m_setFiles.end()));
	}
	if (bOpen || bCancel) {
		ImGui::CloseCurrentPopup();
	}

	ImGui::EndPopup();
}

void UI::drawTree()
{
	ImGui::Begin(TREE_WINDOW, nullptr, ImGuiWindowFlags_HorizontalScrollbar);

	for (const auto& strFile : m_vecFailed) {
		ImGui::TextColored(ImVec4(0.9f, 0.3f, 0.3f, 1.f), "Failed to load: %s", strFile.c_str());
	}

	if (m_document.root().children.empty()) {
		ImGui::TextWrapped("Open IFC or STEP files (Ctrl+O), drop them on the window or pass them on the command line.");
	}

	// IFC spatial structures are deep; keep the labels readable
	ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 12.f);
	for (auto& pModelNode : m_document.root().children) {
		drawTreeNode(*pModelNode);
	}
	ImGui::PopStyleVar();

	m_setReveal.clear();

	ImGui::End();
}

void UI::drawTreeNode(TreeNode& node)
{
	ImGui::PushID(&node);

	if (node.visibility != Visibility::None) {
		bool bChecked = node.visibility != Visibility::Off;
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.f, 0.f));
		ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, node.visibility == Visibility::Mixed);
		if (ImGui::Checkbox("##visible", &bChecked)) {
			m_document.setEnabled(node, node.visibility != Visibility::On);
		}
		ImGui::PopItemFlag();
		ImGui::PopStyleVar();
		ImGui::SameLine();
	}

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
	if (node.children.empty()) {
		flags |= ImGuiTreeNodeFlags_Leaf;
	}
	if (&node == m_pSelectedNode) {
		flags |= ImGuiTreeNodeFlags_Selected;
	}
	if (node.openByDefault) {
		flags |= ImGuiTreeNodeFlags_DefaultOpen;
	}
	if (m_setReveal.count(&node) != 0) {
		ImGui::SetNextItemOpen(true);
	}

	const bool bOpen = ImGui::TreeNodeEx("##node", flags, "%s", node.label.c_str());

	if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
		select(&node);
	}
	if (&node == m_pSelectedNode && m_bScrollToSelection) {
		ImGui::SetScrollHereY();
		ImGui::SetScrollHereX();
		m_bScrollToSelection = false;
	}

	if (ImGui::BeginPopupContextItem()) {
		if (ImGui::MenuItem("Zoom to", nullptr, false, node.instance != nullptr)) {
			select(&node);
			zoomToFit(true);
		}
		if (ImGui::MenuItem("Show only this", nullptr, false, node.visibility != Visibility::None)) {
			m_document.isolate(node);
		}
		if (ImGui::MenuItem("Show default elements")) {
			m_document.showDefault();
		}
		ImGui::EndPopup();
	}

	if (bOpen) {
		for (auto& pChild : node.children) {
			drawTreeNode(*pChild);
		}
		ImGui::TreePop();
	}

	ImGui::PopID();
}

void UI::drawProperties()
{
	ImGui::Begin(PROPERTIES_WINDOW);

	const SdaiInstance sdaiInstance = m_pSelectedNode != nullptr ? m_pSelectedNode->sdaiInstance : 0;
	if (sdaiInstance == 0) {
		ImGui::TextUnformatted("No instance is selected.");
		ImGui::End();
		return;
	}

	if (!m_bPropertiesValid) {
		m_mapReferences.clear();
		m_vecProperties = getInstanceProperties(m_pSelectedNode->model, sdaiInstance);
		m_vecAttributes = getInstanceAttributes(sdaiInstance, m_bDerivedAttributes);
		m_bPropertiesValid = true;
	}

	ImGui::TextWrapped("%s", m_pSelectedNode->label.c_str());

	if (ImGui::BeginTabBar("##tabs")) {
		const ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg |
			ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY;
		for (const bool bAttributes : { false, true }) {
			if (!ImGui::BeginTabItem(bAttributes ? "Attributes" : "Properties")) {
				continue;
			}

			const auto& vecNodes = bAttributes ? m_vecAttributes : m_vecProperties;
			if (vecNodes.empty()) {
				ImGui::TextUnformatted(bAttributes ? "No attributes." : "No properties.");
			}
			else if (ImGui::BeginTable("##table", 2, flags)) {
				ImGui::TableSetupColumn("Name");
				ImGui::TableSetupColumn("Value");
				ImGui::TableSetupScrollFreeze(0, 1);
				ImGui::TableHeadersRow();
				drawPropertyNodes(vecNodes, 0);
				ImGui::EndTable();
			}

			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}

	ImGui::End();
}

void UI::drawPropertyNodes(const std::vector<PropertyNode>& vecNodes, int iDepth)
{
	for (size_t i = 0; i < vecNodes.size(); i++) {
		const PropertyNode& node = vecNodes[i];
		const bool bExpandable = !node.children.empty() || (node.reference != 0 && iDepth < MAX_REFERENCE_DEPTH);

		ImGui::PushID((int)i);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();

		ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth;
		if (!bExpandable) {
			flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
		}
		else if (iDepth == 0 && node.value.empty()) {
			flags |= ImGuiTreeNodeFlags_DefaultOpen;
		}

		const bool bOpen = ImGui::TreeNodeEx("##node", flags, "%s", node.name.c_str());
		if (!node.description.empty() && ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s", node.description.c_str());
		}

		ImGui::TableNextColumn();
		textWithTooltip(node.value, node.value);

		if (bOpen && bExpandable) {
			if (node.reference != 0) {
				auto itReference = m_mapReferences.find(node.reference);
				if (itReference == m_mapReferences.end()) {
					itReference = m_mapReferences.emplace(node.reference,
						getInstanceAttributes(node.reference, m_bDerivedAttributes)).first;
				}
				drawPropertyNodes(itReference->second, iDepth + 1);
			}
			else {
				drawPropertyNodes(node.children, iDepth + 1);
			}
			ImGui::TreePop();
		}

		ImGui::PopID();
	}
}

void UI::drawView()
{
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
	const bool bVisible = ImGui::Begin(VIEW_WINDOW);
	ImGui::PopStyleVar();

	const ImGuiIO& io = ImGui::GetIO();
	const ImVec2 size = ImGui::GetContentRegionAvail();
	if (!bVisible || size.x < 8.f || size.y < 8.f) {
		ImGui::End();
		return;
	}

	const ImVec2 position = ImGui::GetCursorScreenPos();
	const ImVec2 scale = io.DisplayFramebufferScale;
	const ImTextureID texture = m_renderer.resizeViewport(
		(uint32_t)(size.x * scale.x), (uint32_t)(size.y * scale.y));

	ImGui::Image(texture, size);
	ImGui::SetCursorScreenPos(position);
	ImGui::InvisibleButton("##view", size,
		ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);

	if (ImGui::IsItemActive()) {
		const bool bPan = ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle) ||
			io.KeyShift;
		if (bPan) {
			m_camera.pan(io.MouseDelta.x, io.MouseDelta.y, size.y);
		}
		else {
			m_camera.orbit(io.MouseDelta.x, io.MouseDelta.y);
		}
	}

	if (ImGui::IsItemHovered() && io.MouseWheel != 0.f) {
		m_camera.zoom(io.MouseWheel);
	}

	if (ImGui::IsWindowFocused() && !io.WantTextInput) {
		if (ImGui::IsKeyPressed(ImGuiKey_A, false)) {
			zoomToFit(false);
		}
		if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
			zoomToFit(true);
		}
	}

	// A click without dragging selects
	const ImVec2 drag = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.f);
	if (ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
		drag.x * drag.x + drag.y * drag.y < 16.f) {
		const uint32_t iID = m_renderer.pick(
			(uint32_t)((io.MousePos.x - position.x) * scale.x),
			(uint32_t)((io.MousePos.y - position.y) * scale.y));

		TreeNode* pNode = iID != 0 && iID <= m_scene.instances.size() ?
			m_document.findNode(m_scene.instances[iID - 1]) : nullptr;
		select(pNode);

		for (auto pParent = pNode != nullptr ? pNode->parent : nullptr; pParent != nullptr; pParent = pParent->parent) {
			m_setReveal.insert(pParent);
		}
		m_bScrollToSelection = pNode != nullptr;
	}

	m_renderer.setView(m_camera, m_document.controller().getSelectedInstances(), m_bEdges);

	ImGui::End();
}
