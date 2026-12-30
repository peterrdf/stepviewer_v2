#pragma once

#include "_ap_mvc.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

enum class Visibility { None, Off, On, Mixed };

struct TreeNode
{
	std::string label;
	_ap_model* model = nullptr;
	_ap_instance* instance = nullptr; // geometry which is selected/shown/hidden with this node
	SdaiInstance sdaiInstance = 0; // source of properties and attributes
	TreeNode* parent = nullptr;
	std::vector<std::unique_ptr<TreeNode>> children;
	bool openByDefault = false;
	bool geometryOnly = false;
	Visibility visibility = Visibility::None;

	TreeNode* add(const std::string& strLabel);
};

// Loaded models and their structure trees. Independent of the UI.
class Document
{
public:

	_ap_controller& controller() { return m_controller; }
	std::vector<_ap_model*> models() const;
	TreeNode& root() { return m_root; }

	// Replaces the loaded models; returns the files which could not be loaded
	std::vector<std::string> open(const std::vector<std::filesystem::path>& vecPaths);
	void close();

	void setFullDisplayName(bool bFullDisplayName);

	void setEnabled(TreeNode& node, bool bEnable);
	void isolate(TreeNode& node);
	void showDefault();
	void updateVisibility();

	TreeNode* findNode(const _instance* pInstance) const;

	static bool isSupported(const std::filesystem::path& path);
	static bool isDrawable(const _instance* pInstance);

private:

	void buildTree();
	void buildIFCTree(TreeNode& modelNode);
	void buildSTEPTree(TreeNode& modelNode);

	_ap_controller m_controller;
	TreeNode m_root;
	std::unordered_map<const _instance*, TreeNode*> m_mapInstance2Node;
};

std::string toUtf8(const wchar_t* szText);
std::wstring toWide(const std::string& strText);
std::string pathToUtf8(const std::filesystem::path& path);
