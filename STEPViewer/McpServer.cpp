#include "stdafx.h"
#include "McpServer.h"
#include "MainFrm.h"
#include "STEPViewerDoc.h"
#include "STEPViewerView.h"

#ifdef _WIN64
#include "RDF.MCP.h"
#endif

UINT CMcpServer::WM_CALL_HOST = ::RegisterWindowMessage(L"STEPViewer.RDF.MCP.Execute.2");

#ifdef _DEBUG
#define new DEBUG_NEW
#endif


// Application profile
static LPCTSTR szSection = _T("McpSettings");
static LPCTSTR szEnabled = _T("ServerEnabled");
static LPCTSTR szFixed = _T("ServerFixed");
static LPCTSTR szPort = _T("ServerPort");
static LPCTSTR szToken = _T("ServerToken");

#ifdef _WIN64

class CMcpHost;

namespace
{
	std::atomic<UINT_PTR> nextTaskId(1);
	std::mutex taskRegistryMutex;
	std::map<UINT_PTR, CMcpHost*> taskRegistry;

	RDF_MCP_Result Fail(RDF_MCP_Result result, char* error, size_t capacity, const char* text)
	{
		if (error && capacity) {
			strncpy_s(error, capacity, text, _TRUNCATE);
		}
		return result;
	}

	RDF_MCP_Result RefuseOpen(char* error, size_t capacity, const char* message, LPCWSTR userMessage)
	{
		AfxMessageBox(userMessage, MB_OK | MB_ICONWARNING);
		return Fail(RDF_MCP_UNAVAILABLE, error, capacity, message);
	}

	CMySTEPViewerDoc* ViewerDocument()
	{
		auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd());
		return frame ? dynamic_cast<CMySTEPViewerDoc*>(frame->GetActiveDocument()) : nullptr;
	}

	CMySTEPViewerView* ViewerView()
	{
		auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd());
		return frame ? dynamic_cast<CMySTEPViewerView*>(frame->GetActiveView()) : nullptr;
	}
}

class CMcpHost
{
	struct Task {
		RDF_MCP_HostTask function;
		void* context;
		bool claimed = false;
		bool done = false;
		bool refused = false;
	};
	std::mutex m_mutex;
	std::condition_variable m_changed;
	std::map<UINT_PTR, std::shared_ptr<Task>> m_tasks;
	bool m_stopping = false;
	HWND m_window;
	DWORD m_uiThread;

public:
	explicit CMcpHost(HWND window) : m_window(window), m_uiThread(GetCurrentThreadId()) {}

	RDF_MCP_HostCallbacks Callbacks()
	{
		RDF_MCP_HostCallbacks host = {};
		host.structSize = sizeof(host);
		host.userData = this;
		host.execute = Execute;
		host.listModels = ListModels;
		host.openModel = OpenModel;
		host.closeModel = CloseModel;
		host.getCamera = GetCamera;
		host.setCamera = SetCamera;
		return host;
	}

	void Stop()
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stopping = true;
		m_changed.notify_all();
	}

	LRESULT Dispatch(UINT_PTR id)
	{
		std::shared_ptr<Task> task;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			auto it = m_tasks.find(id);
			if (it == m_tasks.end()) return 0;
			task = it->second;
			if (m_stopping || !::IsWindowEnabled(m_window)) {
				task->refused = true;
				m_changed.notify_all();
				return 0;
			}
			task->claimed = true;
		}
		ASSERT(GetCurrentThreadId() == m_uiThread);
		task->function(task->context);
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			task->done = true;
			m_changed.notify_all();
		}
		return 0;
	}

	static LRESULT DispatchRegistered(UINT_PTR id)
	{
		CMcpHost* host = nullptr;
		{
			std::lock_guard<std::mutex> lock(taskRegistryMutex);
			auto it = taskRegistry.find(id);
			if (it == taskRegistry.end()) return 0;
			host = it->second;
		}
		return host->Dispatch(id);
	}

	static RDF_MCP_Result RDF_MCP_CALL Execute(void* data, RDF_MCP_HostTask function, void* context, char* error, size_t capacity)
	{
		auto host = static_cast<CMcpHost*>(data);
		UINT_PTR id = 0;
		bool registered = false;
		bool taskInserted = false;
		try {
			auto task = std::make_shared<Task>();
			task->function = function;
			task->context = context;
			id = nextTaskId.fetch_add(1);
			std::unique_lock<std::mutex> lock(host->m_mutex);
			if (host->m_stopping || !CMcpServer::WM_CALL_HOST)
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Viewer is shutting down or unavailable.");
			host->m_tasks.emplace(id, task);
			taskInserted = true;
			{
				std::lock_guard<std::mutex> registryLock(taskRegistryMutex);
				if (!taskRegistry.emplace(id, host).second) {
					host->m_tasks.erase(id);
					return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Viewer task id collision.");
				}
				registered = true;
			}
			if (!::PostMessage(host->m_window, CMcpServer::WM_CALL_HOST, static_cast<WPARAM>(id), 0)) {
				host->m_tasks.erase(id);
				{
					std::lock_guard<std::mutex> registryLock(taskRegistryMutex);
					taskRegistry.erase(id);
				}
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Could not post a task to the viewer.");
			}
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
			while (!task->done && !task->refused) {
				if (!task->claimed && (host->m_stopping || std::chrono::steady_clock::now() >= deadline)) {
					host->m_tasks.erase(id);
					{
						std::lock_guard<std::mutex> registryLock(taskRegistryMutex);
						taskRegistry.erase(id);
					}
					return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Viewer is busy or shutting down.");
				}
				if (task->claimed) host->m_changed.wait(lock);
				else host->m_changed.wait_until(lock, deadline);
			}
			host->m_tasks.erase(id);
			{
				std::lock_guard<std::mutex> registryLock(taskRegistryMutex);
				taskRegistry.erase(id);
				registered = false;
			}
			if (task->refused)
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Viewer is busy or shutting down.");
			return RDF_MCP_OK;
		}
		catch (...) {
			if (registered || taskInserted) {
				std::lock_guard<std::mutex> lock(host->m_mutex);
				if (taskInserted) host->m_tasks.erase(id);
				if (registered) {
					std::lock_guard<std::mutex> registryLock(taskRegistryMutex);
					taskRegistry.erase(id);
				}
			}
			return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Viewer executor failed.");
		}
	}

	static RDF_MCP_Result RDF_MCP_CALL ListModels(void*, RDF_MCP_HostModelSink sink, void* context, char* error, size_t capacity)
	{
		try {
			auto doc = ViewerDocument();
			if (!doc) return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "No viewer document.");
			for (auto model : doc->getModels()) {
				_ptr<_ap_model> ap(model, false);
				if (ap && ap->getSdaiModel()) {
					CStringA path(CW2A(model->getPath(), CP_UTF8));
					sink(context, ap->getSdaiModel(), path);
				}
			}
			return RDF_MCP_OK;
		}
		catch (...) { return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Could not list viewer models."); }
	}

	static RDF_MCP_Result RDF_MCP_CALL OpenModel(void*, const char* path, SdaiModel* result, char* error, size_t capacity)
	{
		try {
			auto doc = ViewerDocument();
			auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd());
			if (!doc || !frame)
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "No viewer document is available.");
			if (frame->GetBCFView().GetProject())
				return RefuseOpen(error, capacity, "A BCF project is open in the viewer.",
					L"The MCP request cannot open a model while a BCF project is open. Close the BCF project and retry.");
			const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
			if (!length) return Fail(RDF_MCP_INVALID_ARGUMENT, error, capacity, "Invalid UTF-8 path.");
			CString wide;
			MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide.GetBuffer(length), length);
			wide.ReleaseBuffer();
			CString ext = PathFindExtension(wide);
			ext.MakeLower();
			if (ext != L".ifc" && ext != L".step" && ext != L".stp")
				return RefuseOpen(error, capacity, "Viewer bridge supports uncompressed IFC and STEP files only.",
					L"The MCP request cannot open this file through the viewer. Open BCF projects and compressed models using the viewer's File menu.");
			if (!doc->getModels().empty()) {
				auto currentModel = doc->getModels().front();
				CString currentName = currentModel
					? fs::path(currentModel->getPath()).filename().c_str()
					: L"An unnamed model";
				CString requestedName = fs::path(wide.GetString()).filename().c_str();
				CString prompt;
				prompt.Format(
					L"%s is open now.\n\nThe AI agent is requesting to open %s. Do you agree to continue?\n\n"
					L"Continuing will replace the currently open model(s); unsaved changes may be lost.",
					currentName.GetString(), requestedName.GetString());
				if (AfxMessageBox(prompt, MB_OKCANCEL | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDOK)
					return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "The user cancelled opening the model.");
			}
			doc->OpenModels({ wide });
			if (doc->getModels().size() != 1)
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Viewer did not open the model.");
			_ptr<_ap_model> ap(doc->getModels().front(), false);
			if (!ap || !ap->getSdaiModel())
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Viewer did not create an SDAI model.");
			*result = ap->getSdaiModel();
			return RDF_MCP_OK;
		}
		catch (...) { return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Could not open viewer model."); }
	}

	static RDF_MCP_Result RDF_MCP_CALL CloseModel(void*, SdaiModel handle, char* error, size_t capacity)
	{
		try {
			auto doc = ViewerDocument();
			auto frame = dynamic_cast<CMainFrame*>(AfxGetMainWnd());
			if (!doc || !frame || frame->GetBCFView().GetProject())
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "No viewer document or a BCF project is active.");
			for (auto model : doc->getModels()) {
				_ptr<_ap_model> ap(model, false);
				if (ap && ap->getSdaiModel() == handle) {
					doc->removeModels({ model }, false);
					doc->UpdateTitle();
					return RDF_MCP_OK;
				}
			}
			return Fail(RDF_MCP_NOT_FOUND, error, capacity, "Model is not open in the viewer.");
		}
		catch (...) { return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Could not close viewer model."); }
	}

	static RDF_MCP_Result RDF_MCP_CALL GetCamera(void*, RDF_MCP_HostCamera* camera, char* error, size_t capacity)
	{
		try {
			auto view = ViewerView();
			auto doc = ViewerDocument();
			if (!view || !doc || doc->getModels().empty())
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "No model view is available.");
			_ptr<_ap_model> first(doc->getModels().front(), false);
			if (!first || !first->getSdaiModel())
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "The first model has no SDAI handle.");
			BCFCamera kind;
			BCFPoint position, direction, up;
			if (!view->GetBCFView(kind, position, direction, up, camera->viewToWorldScale, camera->fieldOfView, camera->aspectRatio))
				return Fail(RDF_MCP_UNAVAILABLE, error, capacity, "Camera is unavailable.");
			camera->kind = kind == BCFCamera::BCFCameraPerspective ? RDF_MCP_CAMERA_PERSPECTIVE : RDF_MCP_CAMERA_ORTHOGONAL;
			for (int i = 0; i < 3; ++i) {
				camera->viewPoint[i] = position.xyz[i];
				camera->direction[i] = direction.xyz[i];
				camera->upVector[i] = up.xyz[i];
			}
			return RDF_MCP_OK;
		}
		catch (...) { return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Could not read the viewer camera."); }
	}

	static RDF_MCP_Result RDF_MCP_CALL SetCamera(void* data, const RDF_MCP_HostCamera* camera, char* error, size_t capacity)
	{
		try {
			RDF_MCP_HostCamera current = {};
			current.structSize = sizeof(current);
			auto status = GetCamera(data, &current, error, capacity);
			if (status != RDF_MCP_OK) return status;
			BCFPoint position, direction, up;
			for (int i = 0; i < 3; ++i) {
				position.xyz[i] = camera->viewPoint[i];
				direction.xyz[i] = camera->direction[i];
				up.xyz[i] = camera->upVector[i];
			}
			ViewerView()->SetBCFView(camera->kind == RDF_MCP_CAMERA_PERSPECTIVE ? BCFCamera::BCFCameraPerspective : BCFCamera::BCFCameraOrthogonal,
				position, direction, up, camera->viewToWorldScale, camera->fieldOfView,
				camera->aspectRatio > 0 ? camera->aspectRatio : current.aspectRatio);
			return RDF_MCP_OK;
		}
		catch (...) { return Fail(RDF_MCP_INTERNAL_ERROR, error, capacity, "Could not set the viewer camera."); }
	}
};

typedef RDF_MCP_Result(RDF_MCP_CALL* GetStringFn)(RDF_MCP_HttpServerHandle, char*, size_t, size_t*);

static CString GetString(GetStringFn fn, RDF_MCP_HttpServerHandle server)
{
	size_t size = 0;
	fn(server, nullptr, 0, &size);
	if (size == 0) {
		return CString();
	}

	CStringA buffer;
	if (fn(server, buffer.GetBuffer((int)size), size, nullptr) != RDF_MCP_OK) {
		buffer.ReleaseBuffer(0);
		return CString();
	}
	buffer.ReleaseBuffer();

	return CString(CA2W(buffer, CP_UTF8));
}

#endif // _WIN64

CMcpServer::CMcpServer() {}

CMcpServer::~CMcpServer()
{
	Stop();
}

bool CMcpServer::ValidateSettings(const Settings& settings, CString& error)
{
	if (!settings.fixed) {
		return true;
	}

	if (settings.port < 1 || settings.port > 65535) {
		error = L"The port must be a number from 1 to 65535.";
		return false;
	}

	if (settings.token.GetLength() < 16 || settings.token.GetLength() > 256) {
		error = L"The token must be 16 to 256 characters long.";
		return false;
	}

	for (int i = 0; i < settings.token.GetLength(); i++) {
		if (settings.token[i] < L'!' || settings.token[i] > L'~') {
			error = L"The token may contain only printable ASCII characters without spaces.";
			return false;
		}
	}

	return true;
}

bool CMcpServer::Start(const Settings& settings, CString& error)
{
	if (m_server) {
		return true;
	}

	if (!ValidateSettings(settings, error)) {
		return false;
	}

#ifdef _WIN64
	auto res = RDF_MCP_EnableToolset("SDAI");
	if (res != RDF_MCP_OK) {
		error.Format(L"Failed to enable the SDAI toolset: %s", (LPCWSTR)CString(RDF_MCP_ResultToString(res)));
		return false;
	}

	// the token is validated to be ASCII
	CStringA token(settings.token);

	RDF_MCP_HttpOptions options = {};
	options.structSize = sizeof(options);
	if (settings.fixed) {
		options.port = settings.port;
		options.token = token;
	}

	RDF_MCP_HostCallbacks callbacks = {};
	auto window = AfxGetMainWnd();
	if (!window || !window->GetSafeHwnd() || !CMcpServer::WM_CALL_HOST) {
		error = L"The viewer window is unavailable.";
		return false;
	}
	std::unique_ptr<CMcpHost> host(new CMcpHost(window->GetSafeHwnd()));
	callbacks = host->Callbacks();
	res = RDF_MCP_HttpStart(RDF_MCP_API_VERSION, &options, &callbacks, &m_server);
	if (res != RDF_MCP_OK) {
		m_server = nullptr;
		error.Format(L"Failed to start MCP server: %s", (LPCWSTR)CString(RDF_MCP_ResultToString(res)));
		return false;
	}
	m_host = host.release();

	return true;
#else
	error = L"The MCP server is available in 64-bit builds only.";
	return false;
#endif
}

void CMcpServer::OnAppInit()
{
	if (AfxGetApp()->GetProfileInt(szSection, szEnabled, 0)) {
		CString error;
		if (!Enable(true, error)) {
			AfxMessageBox(error, MB_ICONWARNING);
		}
	}
}

void CMcpServer::OnAppExit()
{
	Stop();
}

bool CMcpServer::Enable(bool enable, CString& error)
{
	bool ok = true;

	Stop();

	if (enable) {
		ok = Start(LoadSettings(), error);
	}

	AfxGetApp()->WriteProfileInt(szSection, szEnabled, (enable && ok) ? 1 : 0);

	return ok;
}

CMcpServer::Settings CMcpServer::LoadSettings() const
{
	auto app = AfxGetApp();

	Settings settings;
	settings.fixed = app->GetProfileInt(szSection, szFixed, 0) != 0;
	settings.port = app->GetProfileInt(szSection, szPort, 0);
	settings.token = app->GetProfileString(szSection, szToken, L"");
	return settings;
}

void CMcpServer::SaveSettings(const Settings& settings) const
{
	auto app = AfxGetApp();

	app->WriteProfileInt(szSection, szFixed, settings.fixed ? 1 : 0);
	app->WriteProfileInt(szSection, szPort, settings.port);
	app->WriteProfileString(szSection, szToken, settings.token);
}

bool CMcpServer::CreateMissingSettings(CString& error) const
{
	auto settings = LoadSettings();
	if (settings.port != 0 && !settings.token.IsEmpty()) {
		return true;
	}

	CMcpServer temporary;
	const CMcpServer* source = this;
	if (!IsRunning()) {
		if (!temporary.Start(Settings(), error)) {
			return false;
		}
		source = &temporary;
	}

	if (settings.port == 0) {
		settings.port = source->GetPort();
	}
	if (settings.token.IsEmpty()) {
		settings.token = source->GetToken();
	}

	SaveSettings(settings);
	return true;
}

void CMcpServer::Stop()
{
#ifdef _WIN64
	if (m_server) {
		if (m_host) m_host->Stop();
		RDF_MCP_HttpStop(m_server);
		m_server = nullptr;
	}
	delete m_host;
	m_host = nullptr;
#endif
}

LRESULT CMcpServer::OnCallHost(WPARAM id)
{
#ifdef _WIN64
	return CMcpHost::DispatchRegistered(static_cast<UINT_PTR>(id));
#endif
	return 0;
}

UINT CMcpServer::GetPort() const
{
#ifdef _WIN64
	RDF_MCP_HttpInfo info = {};
	info.structSize = sizeof(info);

	if (m_server && RDF_MCP_HttpGetInfo(m_server, &info) == RDF_MCP_OK) {
		return info.port;
	}
#endif
	return 0;
}

CString CMcpServer::GetUrl() const
{
#ifdef _WIN64
	if (m_server) {
		return GetString(RDF_MCP_HttpGetUrl, m_server);
	}
#endif
	return CString();
}

CString CMcpServer::GetToken() const
{
#ifdef _WIN64
	if (m_server) {
		return GetString(RDF_MCP_HttpGetToken, m_server);
	}
#endif
	return CString();
}
