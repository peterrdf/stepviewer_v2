#pragma once

#include "document.h"
#include "properties.h"
#include "renderer.h"
#include "scene.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

// Menu, model tree, properties and 3D view
class UI
{
public:

	UI(Document& document, Renderer& renderer, Scene& scene);

	void open(const std::vector<std::filesystem::path>& vecPaths);
	void draw();

private:

	void drawMenu();
	void drawOpenDialog();
	void drawTree();
	void drawTreeNode(TreeNode& node);
	void drawProperties();
	void drawPropertyNodes(const std::vector<PropertyNode>& vecNodes, int iDepth);
	void drawView();

	void load(const std::vector<std::filesystem::path>& vecPaths);
	void select(TreeNode* pNode);
	void resetSelection();
	void zoomToFit(bool bSelection);
	void sceneChanged();

	Document& m_document;
	Renderer& m_renderer;
	Scene& m_scene;
	Camera m_camera;

	std::vector<std::filesystem::path> m_vecPending; // loaded after a "Loading..." frame
	int m_iPendingFrames = 0;
	std::vector<std::string> m_vecFailed;

	TreeNode* m_pSelectedNode = nullptr;
	std::set<const TreeNode*> m_setReveal;
	bool m_bScrollToSelection = false;
	bool m_bEdges = true;
	bool m_bDerivedAttributes = false;
	bool m_bLayout = false;

	bool m_bPropertiesValid = false;
	std::vector<PropertyNode> m_vecProperties;
	std::vector<PropertyNode> m_vecAttributes;
	std::map<SdaiInstance, std::vector<PropertyNode>> m_mapReferences;

	bool m_bOpenDialog = false;
	std::filesystem::path m_directory;
	std::set<std::filesystem::path> m_setFiles;
};
