#include "document.h"

#include "_ap_model_factory.h"
#include "_ap_geometry.h"
#include "_ifc_model_structure.h"
#include "_ap242_model_structure.h"

#include <algorithm>
#include <functional>

namespace
{
	std::string lowerExtension(const fs::path& path)
	{
		std::string strExtension = path.extension().string();
		std::transform(strExtension.begin(), strExtension.end(), strExtension.begin(), ::tolower);

		return strExtension;
	}

	std::string displayName(SdaiInstance sdaiInstance, bool bFull)
	{
		return toUtf8(_ap_geometry::getDisplayString(sdaiInstance, bFull).c_str());
	}

	// SPFF header, same items as CModelStructureViewBase::LoadHeader()
	void addHeader(TreeNode& modelNode, SdaiModel sdaiModel)
	{
		static const struct { const char* szName; bool bList; } HEADER[] = {
			{ "Descriptions", true }, { "ImplementationLevel", false }, { "Name", false }, { "TimeStamp", false },
			{ "Authors", true }, { "Organizations", true }, { "PreprocessorVersion", false },
			{ "OriginatingSystem", false }, { "Authorization", false }, { "FileSchemas", true } };

		TreeNode* pHeader = modelNode.add("Header");
		for (int_t iItem = 0; iItem < 10; iItem++) {
			wchar_t* szText = nullptr;
			if (HEADER[iItem].bList) {
				TreeNode* pList = pHeader->add(HEADER[iItem].szName);
				for (int_t i = 0; !GetSPFFHeaderItem(sdaiModel, iItem, i, sdaiUNICODE, (char**)&szText); i++) {
					pList->add(toUtf8(szText));
				}
			}
			else {
				GetSPFFHeaderItem(sdaiModel, iItem, 0, sdaiUNICODE, (char**)&szText);
				pHeader->add(std::string(HEADER[iItem].szName) + " = '" + toUtf8(szText) + "'");
			}
		}
	}

	void addIFCNode(TreeNode& parent, _ifc_node* pIfcNode, bool bFullDisplayName, bool bOpen)
	{
		_ifc_instance* pInstance = pIfcNode->getInstance();

		TreeNode* pNode = parent.add(pInstance != nullptr ?
			displayName(pInstance->getSdaiInstance(), bFullDisplayName) :
			toUtf8(pIfcNode->getGlobalId()));
		pNode->openByDefault = bOpen;

		if (pInstance != nullptr) {
			pNode->instance = pInstance;
			pNode->sdaiInstance = pInstance->getSdaiInstance();

			if (!pIfcNode->children().empty() && Document::isDrawable(pInstance)) {
				TreeNode* pGeometry = pNode->add("geometry");
				pGeometry->instance = pInstance;
				pGeometry->sdaiInstance = pNode->sdaiInstance;
				pGeometry->geometryOnly = true;
			}
		}

		for (auto pChild : pIfcNode->children()) {
			addIFCNode(*pNode, pChild, bFullDisplayName, false);
		}
	}

	void addSTEPNode(TreeNode& parent, _ap242_node* pStepNode, bool bFullDisplayName)
	{
		SdaiInstance sdaiInstance = pStepNode->getSdaiInstance();

		TreeNode* pNode = parent.add(sdaiInstance != 0 ? displayName(sdaiInstance, bFullDisplayName) : pStepNode->getId());
		pNode->instance = pStepNode->getInstance();
		pNode->sdaiInstance = sdaiInstance;

		for (auto pChild : pStepNode->children()) {
			addSTEPNode(*pNode, pChild, bFullDisplayName);
		}
	}

	void enableSubtree(TreeNode& node, bool bEnable)
	{
		if (node.instance != nullptr) {
			node.instance->setEnable(bEnable);
		}

		for (auto& pChild : node.children) {
			enableSubtree(*pChild, bEnable);
		}
	}

	void countInstances(TreeNode& node, int64_t& iTotal, int64_t& iEnabled)
	{
		int64_t iNodeTotal = 0;
		int64_t iNodeEnabled = 0;
		if (node.instance != nullptr && Document::isDrawable(node.instance)) {
			iNodeTotal = 1;
			iNodeEnabled = node.instance->getEnable() ? 1 : 0;
		}

		for (auto& pChild : node.children) {
			countInstances(*pChild, iNodeTotal, iNodeEnabled);
		}

		node.visibility = iNodeTotal == 0 ? Visibility::None :
			iNodeEnabled == 0 ? Visibility::Off :
			iNodeEnabled == iNodeTotal ? Visibility::On : Visibility::Mixed;

		iTotal += iNodeTotal;
		iEnabled += iNodeEnabled;
	}
}

std::string toUtf8(const wchar_t* szText)
{
	return szText != nullptr ? std::string((const char*)CW2A(szText)) : std::string();
}

std::wstring toWide(const std::string& strText)
{
	return std::wstring((const wchar_t*)CA2W(strText.c_str()));
}

std::string pathToUtf8(const std::filesystem::path& path)
{
	return path.u8string();
}

TreeNode* TreeNode::add(const std::string& strLabel)
{
	children.push_back(std::make_unique<TreeNode>());

	TreeNode* pNode = children.back().get();
	pNode->label = strLabel;
	pNode->model = model;
	pNode->parent = this;

	return pNode;
}

std::vector<_ap_model*> Document::models() const
{
	std::vector<_ap_model*> vecModels;
	for (auto pModel : m_controller.getModels()) {
		vecModels.push_back(static_cast<_ap_model*>(pModel));
	}

	return vecModels;
}

/*static*/ bool Document::isSupported(const std::filesystem::path& path)
{
	std::string strExtension = lowerExtension(path);

	return strExtension == ".ifc" || strExtension == ".stp" || strExtension == ".step" ||
		strExtension == ".ifczip" || strExtension == ".stpz";
}

/*static*/ bool Document::isDrawable(const _instance* pInstance)
{
	// Placeholders own the instances of the IFC mapped items
	return pInstance->hasGeometry() || pInstance->getGeometry()->isPlaceholder();
}

std::vector<std::string> Document::open(const std::vector<std::filesystem::path>& vecPaths)
{
	close();

	std::vector<std::string> vecFailed;
	std::vector<_model*> vecModels;

	// Same rules as CMySTEPViewerDoc::OpenModels(): the first model defines the world shared by all models
	const bool bMultipleModels = vecPaths.size() > 1;
	for (const auto& path : vecPaths) {
		std::error_code error;
		if (!fs::is_regular_file(path, error)) {
			vecFailed.push_back(pathToUtf8(path));
			continue;
		}

		const std::wstring strPath = toWide(pathToUtf8(path));
		const std::string strExtension = lowerExtension(path);
		_model* pWorld = vecModels.empty() ? nullptr : vecModels.front();
		const size_t iModelsCount = vecModels.size();

		if (strExtension == ".ifczip" || strExtension == ".stpz") {
			const bool bIFC = strExtension == ".ifczip";
			auto vecSdaiModels = bIFC ?
				_ap_model_factory::openIFCZip(strPath.c_str()) :
				_ap_model_factory::openSTEPGZip(path);

			for (auto& prSdaiModel : vecSdaiModels) {
				if (prSdaiModel.second == 0) {
					continue;
				}

				_ap_model* pModel = nullptr;
				if (bIFC) {
					pModel = new _ifc_model(m_controller.getLog(), bMultipleModels || vecSdaiModels.size() > 1, false);
				}
				else {
					pModel = new _ap242_model(m_controller.getLog(), true, false);
				}

				pModel->setProgress(m_controller.getProgress());
				pModel->setMultiThreadedLoad(m_controller.getMultiThreadedLoad());
				pModel->attachModel(prSdaiModel.first.wstring().c_str(), prSdaiModel.second,
					vecModels.empty() ? nullptr : vecModels.front());
				vecModels.push_back(pModel);
			}
		}
		else {
			auto pModel = _ap_model_factory::load(&m_controller, strPath.c_str(), bMultipleModels, pWorld, false);
			if (pModel != nullptr) {
				vecModels.push_back(pModel);
			}
		}

		if (vecModels.size() == iModelsCount) {
			vecFailed.push_back(pathToUtf8(path));
		}
	}

	if (!vecModels.empty()) {
		m_controller.setModels(vecModels);
	}

	buildTree();

	return vecFailed;
}

void Document::close()
{
	m_mapInstance2Node.clear();
	m_root.children.clear();

	m_controller.selectInstance(nullptr, nullptr);
	m_controller.setModels({});
}

void Document::setFullDisplayName(bool bFullDisplayName)
{
	m_controller.setFullDisplayName(bFullDisplayName);

	buildTree();
}

void Document::buildTree()
{
	m_mapInstance2Node.clear();
	m_root.children.clear();

	for (auto pModel : models()) {
		TreeNode* pModelNode = m_root.add(pathToUtf8(std::filesystem::path(pModel->getPath()).filename()));
		pModelNode->model = pModel;
		pModelNode->openByDefault = true;

		addHeader(*pModelNode, pModel->getSdaiModel());

		if (pModel->getAP() == enumAP::IFC) {
			buildIFCTree(*pModelNode);
		}
		else {
			buildSTEPTree(*pModelNode);
		}
	}

	// First (non "geometry") node of every instance; used to reveal picked instances
	std::function<void(TreeNode&)> index = [&](TreeNode& node) {
		if (node.instance != nullptr && !node.geometryOnly) {
			m_mapInstance2Node.emplace(node.instance, &node);
		}

		for (auto& pChild : node.children) {
			index(*pChild);
		}
	};
	index(m_root);

	updateVisibility();
}

void Document::buildIFCTree(TreeNode& modelNode)
{
	auto pStructure = static_cast<_ifc_model*>(modelNode.model)->getModelStructure();
	const bool bFull = m_controller.getFullDisplayName();

	if (pStructure->getProjectNode() != nullptr) {
		addIFCNode(modelNode, pStructure->getProjectNode(), bFull, true);
	}

	for (auto pNode : { pStructure->getGroupsNode(), pStructure->getUnreferencedNode() }) {
		if (pNode != nullptr && !pNode->children().empty()) {
			addIFCNode(modelNode, pNode, bFull, false);
		}
	}
}

void Document::buildSTEPTree(TreeNode& modelNode)
{
	if (modelNode.model->getGeometries().empty()) {
		return;
	}

	auto pStructure = static_cast<_ap242_model*>(modelNode.model)->getModelStructure();
	for (auto pRootProduct : pStructure->getRootProducts()) {
		addSTEPNode(modelNode, pRootProduct, m_controller.getFullDisplayName());
	}
}

void Document::setEnabled(TreeNode& node, bool bEnable)
{
	enableSubtree(node, bEnable);
	updateVisibility();
}

void Document::isolate(TreeNode& node)
{
	for (auto& pModelNode : m_root.children) {
		enableSubtree(*pModelNode, false);
	}

	for (auto pModel : models()) {
		for (auto pInstance : pModel->getInstances()) {
			pInstance->setEnable(false);
		}
	}

	setEnabled(node, true);
}

void Document::showDefault()
{
	for (auto pModel : models()) {
		if (pModel->getAP() == enumAP::IFC) {
			pModel->resetInstancesEnabledState();
		}
		else {
			for (auto pInstance : pModel->getInstances()) {
				pInstance->setEnable(true);
			}
		}
	}

	updateVisibility();
}

void Document::updateVisibility()
{
	int64_t iTotal = 0;
	int64_t iEnabled = 0;
	countInstances(m_root, iTotal, iEnabled);
}

TreeNode* Document::findNode(const _instance* pInstance) const
{
	if (pInstance == nullptr) {
		return nullptr;
	}

	if (pInstance->getOwner() != nullptr) {
		pInstance = pInstance->getOwner();
	}

	auto itNode = m_mapInstance2Node.find(pInstance);

	return itNode != m_mapInstance2Node.end() ? itNode->second : nullptr;
}
