// McpServerDlg.cpp : implementation file
//

#include "stdafx.h"
#include "STEPViewer.h"
#include "afxdialogex.h"
#include "McpServerDlg.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

// CMcpServerDlg dialog

IMPLEMENT_DYNAMIC(CMcpServerDlg, CDialogEx)

CMcpServerDlg::CMcpServerDlg(CWnd* pParent /*=nullptr*/)
	: CDialogEx(IDD_MCPSERVER, pParent)
{
}

CMcpServerDlg::~CMcpServerDlg()
{
}

void CMcpServerDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_MCP_FIXED, m_fixed);
	DDX_Control(pDX, IDC_MCP_PORT, m_editPort);
	DDX_Control(pDX, IDC_MCP_TOKEN, m_editToken);
	DDX_Text(pDX, IDC_MCP_PORT, m_strPort);
	DDX_Text(pDX, IDC_MCP_STATUS, m_strStatus);
	DDX_Text(pDX, IDC_MCP_URL, m_strUrl);
	DDX_Text(pDX, IDC_MCP_TOKEN, m_strToken);
}


BEGIN_MESSAGE_MAP(CMcpServerDlg, CDialogEx)
	ON_BN_CLICKED(IDC_MCP_FIXED, &CMcpServerDlg::OnClickedFixed)
	ON_BN_CLICKED(IDC_MCP_STARTSTOP, &CMcpServerDlg::OnClickedStartStop)
	ON_BN_CLICKED(IDC_MCP_COPY_URL, &CMcpServerDlg::OnClickedCopyUrl)
	ON_BN_CLICKED(IDC_MCP_COPY_TOKEN, &CMcpServerDlg::OnClickedCopyToken)
END_MESSAGE_MAP()


// CMcpServerDlg message handlers

BOOL CMcpServerDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	m_editToken.SetLimitText(256);

	UpdateControls();

	return TRUE;  // return TRUE unless you set the focus to a control
}

// Brings all controls in sync with the state of the server
void CMcpServerDlg::UpdateControls()
{
	auto& server = theApp.GetMcpServer();
	bool running = server.IsRunning();
	auto settings = server.LoadSettings();

	m_fixed.SetCheck(settings.fixed);

	m_strPort.Empty();
	m_strToken.Empty();
	if (running) {
		m_strPort.Format(L"%u", server.GetPort());
		m_strToken = server.GetToken();
	}
	else if (settings.fixed) {
		if (settings.port) {
			m_strPort.Format(L"%u", settings.port);
		}
		m_strToken = settings.token;
	}
	m_strUrl = server.GetUrl();
	m_strStatus = running ? L"RUNNING" : L"STOPPED";

	// port and token can be edited only for a stopped server with a fixed port and token
	bool editable = settings.fixed && !running;
	m_editPort.SetReadOnly(!editable);
	m_editToken.SetReadOnly(!editable);
	m_fixed.EnableWindow(!running);
	GetDlgItem(IDC_MCP_COPY_URL)->EnableWindow(running);
	GetDlgItem(IDC_MCP_COPY_TOKEN)->EnableWindow(running);
	SetDlgItemText(IDC_MCP_STARTSTOP, running ? L"Stop" : L"Start");

	UpdateData(FALSE);
}

bool CMcpServerDlg::ReadFixedSettings(CMcpServer::Settings& settings)
{
	UpdateData(TRUE);

	settings.fixed = true;
	settings.token = m_strToken;
	settings.port = 0;

	CString error;
	bool digits = !m_strPort.IsEmpty() && m_strPort.GetLength() <= 5;
	for (int i = 0; digits && i < m_strPort.GetLength(); i++) {
		digits = m_strPort[i] >= L'0' && m_strPort[i] <= L'9';
	}

	if (digits) {
		settings.port = (UINT)_wtoi(m_strPort);
	}

	if (!CMcpServer::ValidateSettings(settings, error)) {
		AfxMessageBox(error, MB_ICONSTOP);
		return false;
	}

	return true;
}

void CMcpServerDlg::OnClickedStartStop()
{
	auto& server = theApp.GetMcpServer();

	if (server.IsRunning()) {
		CString error;
		server.Enable(false, error);
	}
	else {
		if (m_fixed.GetCheck()) {
			CMcpServer::Settings settings;
			if (!ReadFixedSettings(settings)) {
				return;
			}
			server.SaveSettings(settings);
		}

		CString error;
		if (!server.Enable(true, error)) {
			AfxMessageBox(error, MB_ICONSTOP);
		}
	}

	UpdateControls();
}

void CMcpServerDlg::OnClickedFixed()
{
	auto& server = theApp.GetMcpServer();

	if (m_fixed.GetCheck()) {
		const wchar_t* warning =
			L"With a fixed port and token the server is reachable at the same address with the same token every time STEPViewer runs.\n\n"
			L"The token is stored unencrypted in the application profile (registry). Anyone who knows the token and the port, "
			L"or can read your profile, gets full access to the server. Use a long random token and do not share it.\n\n"
			L"Use a fixed port and token?";

		if (AfxMessageBox(warning, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
			m_fixed.SetCheck(FALSE);
			return;
		}

		CString error;
		if (!server.CreateMissingSettings(error)) {
			AfxMessageBox(error, MB_ICONSTOP);
			m_fixed.SetCheck(FALSE);
			return;
		}

		auto settings = server.LoadSettings();
		settings.fixed = true;
		server.SaveSettings(settings);
	}
	else {
		auto settings = server.LoadSettings();
		settings.fixed = false;
		server.SaveSettings(settings);
	}

	UpdateControls();
}

void CMcpServerDlg::OnClickedCopyUrl()
{
	CopyToClipboard(m_strUrl);
}

void CMcpServerDlg::OnClickedCopyToken()
{
	CopyToClipboard(m_strToken);
}

void CMcpServerDlg::CopyToClipboard(const CString& text)
{
	if (text.IsEmpty() || !OpenClipboard()) {
		return;
	}

	EmptyClipboard();

	size_t size = ((size_t)text.GetLength() + 1) * sizeof(wchar_t);
	HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, size);
	if (hMem) {
		memcpy(GlobalLock(hMem), text.GetString(), size);
		GlobalUnlock(hMem);
		if (!SetClipboardData(CF_UNICODETEXT, hMem)) {
			GlobalFree(hMem);
		}
	}

	CloseClipboard();
}
