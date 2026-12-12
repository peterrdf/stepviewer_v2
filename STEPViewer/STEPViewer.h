
// STEPViewer.h : main header file for the STEPViewer application
//
#pragma once

#ifndef __AFXWIN_H__
	#error "include 'stdafx.h' before including this file for PCH"
#endif

#include "resource.h"       // main symbols
#include "McpServer.h"


// CMySTEPViewerApp:
// See STEPViewer.cpp for the implementation of this class
//

class CMySTEPViewerApp : public CWinAppEx
{
public:
	CMySTEPViewerApp();


// Overrides
public:
	virtual BOOL InitInstance();
	virtual int ExitInstance();

// Implementation
	UINT  m_nAppLook;
	BOOL  m_bHiColorIcons;

	virtual void PreLoadState();
	virtual void LoadCustomState();
	virtual void SaveCustomState();

	virtual CDocument* OpenDocumentFile(LPCTSTR lpszFileName) override { return OpenDocumentFile(lpszFileName, TRUE); }
	virtual CDocument* OpenDocumentFile(LPCTSTR lpszFileName, BOOL bAddToMRU) override;


	CMcpServer& GetMcpServer() { return m_mcpServer; }

	afx_msg void OnAppAbout();
	afx_msg void OnViewMcpServer();
	DECLARE_MESSAGE_MAP()

private:
	CMcpServer m_mcpServer;
};

extern CMySTEPViewerApp theApp;
