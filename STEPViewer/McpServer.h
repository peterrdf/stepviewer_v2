#pragma once

struct RDF_MCP_HttpServer;
class CMcpHost;

// Embedded RDF.MCP HTTP server
class CMcpServer
{
public:
	// Settings stored in the application profile
	struct Settings
	{
		bool    fixed = false; // use the port and token below instead of a free port and a generated token
		UINT    port = 0;
		CString token;
	};

public:
	static UINT WM_CALL_HOST;

public:
	// returns false and the reason in error setting are not acceptable.
	static bool ValidateSettings(const Settings& settings, CString& error);

public:
	CMcpServer();
	~CMcpServer();

	CMcpServer(const CMcpServer&) = delete;
	CMcpServer& operator=(const CMcpServer&) = delete;

public:
	// Call from the application InitInstance / ExitInstance; the server is off unless the user enabled it
	void OnAppInit();
	void OnAppExit();
	
    //handler for WM_CALL_HOST
	LRESULT OnCallHost(WPARAM id);

	// Starts (restarts if running) or stops the server and saves the setting (off by default); on failure the setting is off.
	// Enables the SDAI toolset, listens on 127.0.0.1 with the fixed port and token or, if not fixed, on a free port
	// with a generated token; returns false and the reason in error on failure
	bool Enable(bool enable, CString& error);
	
public:
	//running state
	bool IsRunning() const { return m_server != nullptr; }

	UINT    GetPort() const;
	CString GetUrl() const;
	CString GetToken() const;

public:
	// Port and token settings in the application profile
	Settings LoadSettings() const;
	void SaveSettings(const Settings& settings) const;

	// Fills port and token that are not in the profile with the values of the running server or, if it is off,
	// with a free port and a generated token; the values saved earlier are kept
	bool CreateMissingSettings(CString& error) const;

private:
	// Starts HTTP with the viewer callbacks; temporary servers use the same dispatch path.
	bool Start(const Settings& settings, CString& error);
	void Stop();

private:
	RDF_MCP_HttpServer* m_server = nullptr;
	CMcpHost* m_host = nullptr;
};
