
// STEPViewerDoc.cpp : implementation of the CMySTEPViewerDoc class
//

#include "stdafx.h"
// SHARED_HANDLERS can be defined in an ATL project implementing preview, thumbnail
// and search filter handlers and allows sharing of document code with that project.
#ifndef SHARED_HANDLERS
#include "STEPViewer.h"
#endif

#include "STEPViewerDoc.h"
#include "MainFrm.h"
#include <propkey.h>

#include "IDSCheckerDialog.h"

#include "ProgressDialog.h"

#include "_ap_model_factory.h"
#ifdef _GLTF_SUPPORT
#include "_ap2gltf.h"
#include "_ap2glb.h"
#endif

#include "../decorations/tree_generator.cpp"
#include "../decorations/TreeGenerator.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	bool IsBCFFile(LPCTSTR filePath)
	{
		if (!filePath) {
			return false;
		}
		const size_t length = wcslen(filePath);
		return (length >= 4 && _wcsicmp(filePath + length - 4, L".bcf") == 0) ||
			(length >= 7 && _wcsicmp(filePath + length - 7, L".bcfzip") == 0);
	}

	CString GetOpenFileFilter()
	{
		CString filter(DESIGN_MODELS_FILTER);

		const CString allFiles = L"All Files (*.*)|*.*||";
		if (filter.Right(allFiles.GetLength()) == allFiles) {
			filter.Delete(filter.GetLength() - allFiles.GetLength(), allFiles.GetLength());
		}

		filter += BCF_PACKAGES_FILTER;

		return filter;
	}

	CString GetFileTitle(LPCTSTR filePath)
	{
		if (!filePath || !*filePath) {
			CString s;
			s.LoadString(IDS_UNTITLED);
			return s;
		}

		const fs::path path(filePath);
		return path.filename().c_str();
	}
}

// ************************************************************************************************
/*virtual*/ void CMySTEPViewerDoc::saveInstance(_instance* pInstance) /*override*/
{
	if (pInstance == nullptr) {
		return;
	}	
	CString strValidFileName = validateFileName(
		_ap_geometry::getDisplayString(dynamic_cast<_ap_instance*>(pInstance)->getSdaiInstance(), false).c_str()).c_str();

#ifdef _GLTF_SUPPORT
	TCHAR szFilters[] = _T("BIN Files (*.bin)|*.bin|TTL Files (*.ttl)|*.ttl|glTF Files (*.gltf)|*.gltf|glTF Binary Files (*.glb)|*.glb||");
#else
	TCHAR szFilters[] = _T("BIN Files (*.bin)|*.bin||");
#endif
	CFileDialog dlgFile(FALSE, _T("bin"), strValidFileName,
		OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, szFilters);

	if (dlgFile.DoModal() != IDOK) {
		return;
	}

	auto pAPInstance = dynamic_cast<_ap_instance*>(pInstance);
	if (pAPInstance == nullptr) {
		ASSERT(FALSE);
		return;
	}

	auto pModel = getModelByOwlInstance(pAPInstance->getOwlModel());
	if (pModel == nullptr) {
		ASSERT(FALSE);
		return;
	}

#ifdef _GLTF_SUPPORT
	fs::path pathModel = (LPCWSTR)dlgFile.GetPathName();
	string strExtension = pathModel.extension().string();
	std::transform(strExtension.begin(), strExtension.end(), strExtension.begin(), ::tolower);

	if (strExtension == ".gltf") {
		_c_log log(nullptr);

		_ap2gltf::_exporter exporter(pModel, (LPCSTR)CW2A(dlgFile.GetPathName()), true);
		exporter.setLog(&log);
		exporter.writeModelMetadataJSON() = false;
		exporter.execute({ pAPInstance->getSdaiInstance() });
	}
	else if (strExtension == ".glb") {
		_c_log log(nullptr);

		_ap2glb::_exporter exporter(pModel, (LPCSTR)CW2A(dlgFile.GetPathName()));
		exporter.setLog(&log);
		exporter.writeModelMetadataJSON() = false;
		exporter.execute({ pAPInstance->getSdaiInstance() });
	}
	else if ((strExtension == ".bin") || (strExtension == ".ttl")) {		
		_ptr<_ifc_model> ifcModel(pModel, false);
		if (ifcModel) {
			OwlInstance owlMapConversionTransformationInstance = ifcModel->createMapConversionTransformation();
			pAPInstance->saveInstance((LPCWSTR)dlgFile.GetPathName(), owlMapConversionTransformationInstance);
			if (owlMapConversionTransformationInstance != 0) {
				RemoveInstance(owlMapConversionTransformationInstance);
			}
		}
		else {
			pAPInstance->saveInstance((LPCWSTR)dlgFile.GetPathName());
		}
	}
	else {
		ASSERT(FALSE);
	}
#else
	pAPInstance->saveInstance((LPCWSTR)dlgFile.GetPathName());
#endif
}

// ************************************************************************************************
class CLoadTask : public CTask {

private: // Fields

	const function<void(void)>& m_funcRun;

public: // Methods

	CLoadTask(const function<void(void)>& funcRun)
		: CTask()
		, m_funcRun(funcRun)
	{
	}

	virtual ~CLoadTask()
	{
	}

	virtual void Run() override
	{
		m_funcRun();
	}
};

class UpdateTitleGuard
{
public:
	UpdateTitleGuard(CMySTEPViewerDoc* pDoc) : m_pDoc(pDoc) {}
	~UpdateTitleGuard() { if (m_pDoc) m_pDoc->UpdateTitle(); }
private:
	CMySTEPViewerDoc* m_pDoc;
};

void CMySTEPViewerDoc::OpenModels(const vector<CString>& vecPaths)
{
    UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	setModel(nullptr);

	if (vecPaths.size() == 1 && IsBCFFile(vecPaths[0])) {
		if (OpenBCFFile(vecPaths[0])) {
			return;
		}
	}

	vector<_model*> vecModels;

	if (vecPaths.size() == 1) {
		fs::path pathModel = (LPCWSTR)vecPaths[0];
		string strExtension = pathModel.extension().string();
		std::transform(strExtension.begin(), strExtension.end(), strExtension.begin(), ::tolower);

		function<void(void)> funcLoadSTEPModel = [this, &strExtension, &vecModels, &vecPaths](void) {
			if (strExtension == ".ifczip") {
				vecModels = _ap_model_factory::loadIFCZip(this, (LPCWSTR)vecPaths[0]);
			}
			else if (strExtension == ".stpz") {
				vecModels = _ap_model_factory::loadSTEPGZip(this, (LPCWSTR)vecPaths[0]);
			}
			else {
				auto pModel = _ap_model_factory::load(this, (LPCWSTR)vecPaths[0], false, nullptr, false);
				if (pModel) {
					vecModels.push_back(pModel);
				}
			}			
			};

		CLoadTask loadTask(funcLoadSTEPModel);
#ifdef _PROGRESS_UI_SUPPORT
		if (getShowProgressDialog()) {
			CProgressDialog progressDlg(::AfxGetMainWnd(), &loadTask);
			getLogHub()->addLogView(&progressDlg);
			getProgressHub()->addProgressView(&progressDlg);

			progressDlg.DoModal();

			getLogHub()->removeLogView(&progressDlg);
			getProgressHub()->removeProgressView(&progressDlg);
		}
		else {
#endif
			loadTask.Run();
#ifdef _PROGRESS_UI_SUPPORT
		}
#endif
		if (!vecModels.empty()) {
			setModels(vecModels);
			// MRU
			AfxGetApp()->AddToRecentFileList(vecPaths[0]);
		}

		return;
	}

	vector<CString> vecIfcPaths;
	for (auto strPath : vecPaths) {
		fs::path pathModel = (LPCWSTR)strPath;
		string strExtension = pathModel.extension().string();
		std::transform(strExtension.begin(), strExtension.end(), strExtension.begin(), ::tolower);

		if (strExtension == ".ifc") {
			vecIfcPaths.push_back(strPath);
		}
	}

	if (vecIfcPaths.empty()) {
		AfxMessageBox(L"No IFC files found in the selection.", MB_ICONERROR | MB_OK);
		return;
	}

	function<void(void)> funcLoadIFCModels = [this, &vecModels, &vecIfcPaths](void) {
		for (auto strPath : vecIfcPaths) {
			auto pModel = _ap_model_factory::load(this, strPath, vecIfcPaths.size() > 1, !vecModels.empty() ? vecModels.front() : nullptr, false);
			vecModels.push_back(pModel);
		}
		};

	CLoadTask loadTask(funcLoadIFCModels);
#ifdef _PROGRESS_UI_SUPPORT
	if (getShowProgressDialog()) {
		CProgressDialog progressDlg(::AfxGetMainWnd(), &loadTask);
		getLogHub()->addLogView(&progressDlg);
		getProgressHub()->addProgressView(&progressDlg);

		progressDlg.DoModal();

		getLogHub()->removeLogView(&progressDlg);
		getProgressHub()->removeProgressView(&progressDlg);
	}
	else {
#endif
		loadTask.Run();
#ifdef _PROGRESS_UI_SUPPORT
	}
#endif
	if (!vecModels.empty()) {
		setModels(vecModels);
		// MRU
		AfxGetApp()->AddToRecentFileList(vecIfcPaths[0]);
	}
}

CBCFView* CMySTEPViewerDoc::GetBCFView()
{
	if (auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd())) {
		return &frame->GetBCFView();
	}
    return nullptr;
}

bool CMySTEPViewerDoc::OpenBCFFile(CString filePath)
{
    if (auto view = GetBCFView()) {
        return view->OpenProject(filePath);
	}
	return false;
}



// ************************************************************************************************
// CMySTEPViewerDoc

IMPLEMENT_DYNCREATE(CMySTEPViewerDoc, CDocument)

BEGIN_MESSAGE_MAP(CMySTEPViewerDoc, CDocument)
	ON_COMMAND(ID_FILE_OPEN, &CMySTEPViewerDoc::OnFileOpen)
	ON_COMMAND(ID_FILE_NEW_BCF, &CMySTEPViewerDoc::OnFileNewBCF)
	ON_COMMAND(ID_FILE_OPEN_BCF, &CMySTEPViewerDoc::OnFileOpenBCF)
	ON_COMMAND(ID_FILE_SAVE_BCF, &CMySTEPViewerDoc::OnFileSaveBCF)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_BCF, &CMySTEPViewerDoc::OnUpdateFileSaveBCF)
	ON_COMMAND(ID_FILE_CLOSE_BCF, &CMySTEPViewerDoc::OnFileCloseBCF)
	ON_UPDATE_COMMAND_UI(ID_FILE_CLOSE_BCF, &CMySTEPViewerDoc::OnUpdateFileCloseBCF)
	ON_COMMAND(ID_VIEW_ZOOM_OUT, &CMySTEPViewerDoc::OnViewZoomOut)
	ON_COMMAND(ID_VIEW_MODEL_CHECKER, &CMySTEPViewerDoc::OnViewModelChecker)
	ON_UPDATE_COMMAND_UI(ID_VIEW_MODEL_CHECKER, &CMySTEPViewerDoc::OnUpdateViewModelChecker)
	ON_COMMAND(ID_FILE_SAVE, &CMySTEPViewerDoc::OnFileSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, &CMySTEPViewerDoc::OnUpdateFileSave)
	ON_COMMAND(ID_FILE_SAVE_AS, &CMySTEPViewerDoc::OnFileSaveAs)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, &CMySTEPViewerDoc::OnUpdateFileSaveAs)
	ON_COMMAND(ID_EXPORT_AS_GLTF, &CMySTEPViewerDoc::OnExportAsGltf)
	ON_UPDATE_COMMAND_UI(ID_EXPORT_AS_GLTF, &CMySTEPViewerDoc::OnUpdateExportAsGltf)
	ON_COMMAND(ID_VIEW_IDS_CHECKER, &CMySTEPViewerDoc::OnViewIdsChecker)
	ON_UPDATE_COMMAND_UI(ID_VIEW_IDS_CHECKER, &CMySTEPViewerDoc::OnUpdateViewIdsChecker)
	ON_COMMAND(ID_EXPORT_AS_GLTF_BINARY, &CMySTEPViewerDoc::OnExportAsGltfBinary)
	ON_UPDATE_COMMAND_UI(ID_EXPORT_AS_GLTF_BINARY, &CMySTEPViewerDoc::OnUpdateExportAsGltfBinary)
	ON_COMMAND(ID_ADD_DECORATION_TREE, &CMySTEPViewerDoc::OnAdddecorationTree)
END_MESSAGE_MAP()


// CMySTEPViewerDoc construction/destruction

CMySTEPViewerDoc::CMySTEPViewerDoc()
{
}

CMySTEPViewerDoc::~CMySTEPViewerDoc()
{
}

BOOL CMySTEPViewerDoc::OnNewDocument()
{
	UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (!ReadyToOpenOrNewDoc()) {
		return FALSE;
    }

	if (!CDocument::OnNewDocument()) {
		return FALSE;
	}

	setModel(nullptr);
	
	return TRUE;
}

BOOL CMySTEPViewerDoc::OnOpenDocument(LPCTSTR lpszPathName)
{
	UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (!ReadyToOpenOrNewDoc()) {
		return FALSE;
	}

	if (!CDocument::OnOpenDocument(lpszPathName))
		return FALSE;

	if (IsBCFFile(lpszPathName)) {
		if (OpenBCFFile(lpszPathName)) {
			return TRUE;
		}
		return FALSE;
	}

	fs::path pathModel = lpszPathName;
	string strExtension = pathModel.extension().string();
	std::transform(strExtension.begin(), strExtension.end(), strExtension.begin(), ::tolower);

	vector<_model*> vecModels;

	function<void(void)> funcLoadSTEPModel = [this, &strExtension, &vecModels, &lpszPathName](void) {
		if (strExtension == ".ifczip") {
			vecModels = _ap_model_factory::loadIFCZip(this, lpszPathName);			
		}
		else if (strExtension == ".stpz") {
			vecModels = _ap_model_factory::loadSTEPGZip(this, lpszPathName);
		}
		else {
			auto pModel = _ap_model_factory::load(this, lpszPathName, false, nullptr, false);
			if (pModel) {
				vecModels.push_back(pModel);
			}
		}
		};

	CLoadTask loadTask(funcLoadSTEPModel);
#ifdef _PROGRESS_UI_SUPPORT
	if (getShowProgressDialog()) {
		CProgressDialog progressDlg(::AfxGetMainWnd(), &loadTask);
		getLogHub()->addLogView(&progressDlg);
		getProgressHub()->addProgressView(&progressDlg);

		progressDlg.DoModal();

		getLogHub()->removeLogView(&progressDlg);
		getProgressHub()->removeProgressView(&progressDlg);
	}
	else {
#endif
		loadTask.Run();
#ifdef _PROGRESS_UI_SUPPORT
	}
#endif
	if (!vecModels.empty()) {
		setModels(vecModels);

		// MRU
		AfxGetApp()->AddToRecentFileList(lpszPathName);
	}

	return TRUE;
}


// CMySTEPViewerDoc serialization

void CMySTEPViewerDoc::Serialize(CArchive& ar)
{
	if (ar.IsStoring()) {
		// TODO: add storing code here
	}
	else {
		// TODO: add loading code here
	}
}

#ifdef SHARED_HANDLERS

// Support for thumbnails
void CMySTEPViewerDoc::OnDrawThumbnail(CDC& dc, LPRECT lprcBounds)
{
	// Modify this code to draw the document's data
	dc.FillSolidRect(lprcBounds, RGB(255, 255, 255));

	CString strText = _T("TODO: implement thumbnail drawing here");
	LOGFONT lf;

	CFont* pDefaultGUIFont = CFont::FromHandle((HFONT)GetStockObject(DEFAULT_GUI_FONT));
	pDefaultGUIFont->GetLogFont(&lf);
	lf.lfHeight = 36;

	CFont fontDraw;
	fontDraw.CreateFontIndirect(&lf);

	CFont* pOldFont = dc.SelectObject(&fontDraw);
	dc.DrawText(strText, lprcBounds, DT_CENTER | DT_WORDBREAK);
	dc.SelectObject(pOldFont);
}

// Support for Search Handlers
void CMySTEPViewerDoc::InitializeSearchContent()
{
	CString strSearchContent;
	// Set search contents from document's data. 
	// The content parts should be separated by ";"

	// For example:  strSearchContent = _T("point;rectangle;circle;ole object;");
	SetSearchContent(strSearchContent);
}

void CMySTEPViewerDoc::SetSearchContent(const CString& value)
{
	if (value.IsEmpty()) {
		RemoveChunk(PKEY_Search_Contents.fmtid, PKEY_Search_Contents.pid);
	}
	else {
		CMFCFilterChunkValueImpl* pChunk = nullptr;
		ATLTRY(pChunk = new CMFCFilterChunkValueImpl);
		if (pChunk != nullptr) {
			pChunk->SetTextValue(PKEY_Search_Contents, value, CHUNK_TEXT);
			SetChunkValue(pChunk);
		}
	}
}

#endif // SHARED_HANDLERS

// CMySTEPViewerDoc diagnostics

#ifdef _DEBUG
void CMySTEPViewerDoc::AssertValid() const
{
	CDocument::AssertValid();
}

void CMySTEPViewerDoc::Dump(CDumpContext& dc) const
{
	CDocument::Dump(dc);
}
#endif //_DEBUG


// CMySTEPViewerDoc commands

void CMySTEPViewerDoc::OnFileOpen()
{
	UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (!ReadyToOpenOrNewDoc()) {
		return;
    }

	const CString filter = GetOpenFileFilter();
	CFileDialog dlgFile(TRUE, nullptr, _T(""),
		OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_ALLOWMULTISELECT, filter);
	if (dlgFile.DoModal() != IDOK) {
		return;
	}

	vector<CString> vecModels;
	POSITION pos(dlgFile.GetStartPosition());
	while (pos != nullptr) {
		CString strFileName = dlgFile.GetNextPathName(pos);
		vecModels.push_back(strFileName);
	}
	if (vecModels.empty()) {
		return;
	}

	const auto bcf = std::find_if(vecModels.begin(), vecModels.end(),
		[](const CString& path) { return IsBCFFile(path); });
	if (bcf != vecModels.end()) {
		if (vecModels.size() != 1) {
			AfxMessageBox(L"Open one BCF package at a time, without design models.",
				MB_OK | MB_ICONINFORMATION);
			return;
		}
		OpenBCFFile(*bcf);
		return;
	}

	AfxGetApp()->AddToRecentFileList(vecModels[0]);
	OpenModels(vecModels);
}

void CMySTEPViewerDoc::OnFileNewBCF()
{
    UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (!ReadyToOpenOrNewDoc()) {
		return;
	}

	if (auto view = GetBCFView()) {
		view->NewProject();
	}
}

void CMySTEPViewerDoc::OnFileOpenBCF()
{
	UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (!ReadyToOpenOrNewDoc()) {
		return;
	}

	OpenBCFFile(NULL);
}

void CMySTEPViewerDoc::OnFileSaveBCF()
{
	UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (auto view = GetBCFView()) {
		view->SaveProject();
	}
}

void CMySTEPViewerDoc::OnUpdateFileSaveBCF(CCmdUI* commandUI)
{
	bool enable = false;
	if (auto view = GetBCFView()) {
		enable = view->GetProject();
	}
	commandUI->Enable(enable);
}

void CMySTEPViewerDoc::OnFileCloseBCF()
{
	UpdateTitleGuard _updateTitleGuard(this);//update title at the end of this function

	if (auto view = GetBCFView()) {
		view->CloseProject(true);
	}
}

void CMySTEPViewerDoc::OnUpdateFileCloseBCF(CCmdUI* commandUI)
{
    bool enable = false;
	if (auto view = GetBCFView()) {
		enable = view->GetProject();
	}
	commandUI->Enable(enable);
}

void CMySTEPViewerDoc::OnViewZoomOut()
{
	zoomOut();
}

void CMySTEPViewerDoc::DeleteContents()
{
	m_wndModelChecker.Hide(true);
	__super::DeleteContents();
}

void CMySTEPViewerDoc::OnCloseDocument()
{
	if (auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd())) {
		frame->GetBCFView().OnCloseMainDocument();
	}

	__super::OnCloseDocument();
}

BOOL CMySTEPViewerDoc::SaveModified()
{
	if (auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd())) {
		if (!frame->GetBCFView().AskAndSaveModified()) {
			return FALSE;
		}
	}

	return __super::SaveModified();
}

void CMySTEPViewerDoc::OnViewModelChecker()
{
	if (m_wndModelChecker.IsVisible()) {
		m_wndModelChecker.Hide(false);
	}
	else {
		m_wndModelChecker.Show();
	}
}

void CMySTEPViewerDoc::OnUpdateViewModelChecker(CCmdUI* pCmdUI)
{
	auto visible = m_wndModelChecker.IsVisible();
	pCmdUI->SetCheck(visible);
}

void CMySTEPViewerDoc::OnFileSave()
{
	_ptr<_ap_model> apModel(getModels()[0]);

	CString strFiler;
	CString strExtension;
	if (apModel->getAP() == enumAP::STEP) {
		strFiler = STEP_MODELS_FILTER;
		strExtension = L"ifc";
	}
	else if (apModel->getAP() == enumAP::IFC) {
		strFiler = IFC_MODELS_FILTER;
		strExtension = L"step";
	}
	else  if (apModel->getAP() == enumAP::CIS2) {
		strFiler = CIS2_MODELS_FILTER;
		strExtension = L"stp";
	}
	else {
		ASSERT(FALSE);

		return;
	}

	CFileDialog dlgFile(FALSE, strExtension, apModel->getPath(), OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, strFiler);
	if (dlgFile.DoModal() != IDOK) {
		return;
	}

	sdaiSaveModelBNUnicode(apModel->getSdaiModel(), (LPCWSTR)dlgFile.GetPathName());
}

void CMySTEPViewerDoc::OnUpdateFileSave(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(getModels().size() == 1);
}

void CMySTEPViewerDoc::OnFileSaveAs()
{
	OnFileSave();
}

void CMySTEPViewerDoc::OnUpdateFileSaveAs(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(getModels().size() == 1);
}

void CMySTEPViewerDoc::OnExportAsGltf()
{
#ifdef _GLTF_SUPPORT
	fs::path pthInputFile = getModels()[0]->getPath();

	TCHAR szFilters[] = _T("glTF Files (*.gltf)|*.gltf||");
	CFileDialog dlgFile(FALSE, _T("gltf"), pthInputFile.wstring().c_str(),
		OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, szFilters);

	if (dlgFile.DoModal() != IDOK) {
		return;
	}

	_c_log log(nullptr);

	_ap2gltf::_exporter exporter(getModels()[0], (LPCSTR)CW2A(dlgFile.GetPathName()), true);
	exporter.setLog(&log);
	exporter.writeModelMetadataJSON() = false;
	exporter.execute();
#endif
}

void CMySTEPViewerDoc::OnUpdateExportAsGltf(CCmdUI* pCmdUI)
{
#ifdef _GLTF_SUPPORT
	pCmdUI->Enable(getModels().size() == 1);
#else
	pCmdUI->Enable(FALSE);
#endif
}

void CMySTEPViewerDoc::OnExportAsGltfBinary()
{
	fs::path pthInputFile = getModels()[0]->getPath();

	TCHAR szFilters[] = _T("glTF Binary Files (*.glb)|*.glb||");
	CFileDialog dlgFile(FALSE, _T("glb"), pthInputFile.wstring().c_str(),
		OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, szFilters);

	if (dlgFile.DoModal() != IDOK) {
		return;
	}

	_c_log log(nullptr);

	_ap2glb::_exporter exporter(getModels()[0], (LPCSTR)CW2A(dlgFile.GetPathName()));
	exporter.setLog(&log);
	exporter.writeModelMetadataJSON() = false;
	exporter.execute();
}

void CMySTEPViewerDoc::OnUpdateExportAsGltfBinary(CCmdUI* pCmdUI)
{
#ifdef _GLTF_SUPPORT
	pCmdUI->Enable(getModels().size() == 1);
#else
	pCmdUI->Enable(FALSE);
#endif
}

void CMySTEPViewerDoc::OnViewIdsChecker()
{
	CIDSCheckerDialog dlgIDSChecker(getModels()[0], ::AfxGetMainWnd());
	dlgIDSChecker.DoModal();
}

void CMySTEPViewerDoc::OnUpdateViewIdsChecker(CCmdUI* pCmdUI)
{
	BOOL bEnable = FALSE;
	if (getModels().size() == 1) {
		bEnable = _ptr<_ap_model>(getModels()[0])->getAP() == enumAP::IFC;
	}
	pCmdUI->Enable(bEnable);
}

void CMySTEPViewerDoc::UpdateTitle()
{
	CString title;
	CString path;

	auto bcfView = GetBCFView();
	if (bcfView && bcfView->GetProject()) {

		path = bcfView->GetBCFFilePath();
		title = L"BCF: " + GetFileTitle(path);
	}
	else {
		for (auto model : getModels()) {

			auto modelPath = model->getPath();

			if (!title.IsEmpty()) {
				title += L"; ";
			}
			title += GetFileTitle(modelPath);
		}

		if (getModels().size() == 1) {
			path = getModels()[0]->getPath();
        }

		if (title.IsEmpty()) {
			title.LoadString(IDS_EMPTY);
		}
	}

	if (!path.IsEmpty())
		SetPathName(path, FALSE);
	else
		m_strPathName.Empty();

    SetTitle(title);
}

bool CMySTEPViewerDoc::ReadyToOpenOrNewDoc()
{
	if (auto bcfView = GetBCFView()) {
		return bcfView->AskAndSaveModified();
	}
    return true;
}

void CMySTEPViewerDoc::OnAdddecorationTree()
{
	TreeGenerator treeGenerator;
	treeGenerator.generate(5.0, 12.0, 4.0, 0.0, 0.0, 0.0, "D:/Temp/FractalsTree.bin"); // w=5.0, h=12.0, d=4.0, X=0, Y=0, Z=0
	// Example 1: Default pine tree
	// tree_generator 5.0 12.0 4.0

	//Tree3DGenerator treeGenerator(5.0, 12.0, 4.0, 0.0, 0.0, 0.0); // w=5.0, h=12.0, d=4.0, X=0, Y=0, Z=0	
	//treeGenerator.generateTree();
	//treeGenerator.saveModel("D:/Temp/pine.bin");

	/*OwlModel owlTreeModel = CreateTree(5.0, 15.0, 5.0, 0.0, 0.0, 0.0);
	SaveModelW(owlTreeModel, L"D:/Temp/ChestnutOakTree.bin");
	CloseModel(owlTreeModel);*/
}
