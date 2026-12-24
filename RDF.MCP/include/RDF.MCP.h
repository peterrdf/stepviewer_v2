/*
 * RDF.MCP public API (ADR-0013).
 *
 * Plain C ABI: no C++ types cross this boundary, so a client may be built with a different compiler,
 * CRT (`/MT` or `/MD`) and _ITERATOR_DEBUG_LEVEL than the library (the static library itself is built with `/MT`, `/MTd`; a static-library client must match it). The header compiles as C and as C++.
 *
 * The public API is transport-level: it starts and stops transports (stdio, HTTP) and reports their state.
 * It has no entry point that takes or returns MCP/JSON-RPC messages.
 *
 * Conventions for all functions, present and future:
 *  - Text is UTF-8, passed as (const char*, size_t) or NUL-terminated strings.
 *  - Functions that can fail return an RDF_MCP_Result; output values are written only on RDF_MCP_OK.
 *  - Memory is owned by whoever allocated it; the library never returns memory that the client must free.
 *  - No exception crosses the boundary.
 *  - stdout is never written by the library (ADR-0005).
 */
#ifndef RDF_MCP_H
#define RDF_MCP_H

#include <stddef.h>
#include <stdint.h>

#include <ifcengine.h>

#define RDF_MCP_VERSION_MAJOR 0
#define RDF_MCP_VERSION_MINOR 1
#define RDF_MCP_VERSION_PATCH 0

/*
 * Version of this header; changes only when the API changes: major on breaking changes, minor on additions.
 * 2.0 (ADR-0019): RDF_MCP_RunStdio and RDF_MCP_HttpStart take the host callbacks (may be NULL).
 */
#define RDF_MCP_API_VERSION_MAJOR 2
#define RDF_MCP_API_VERSION_MINOR 0
#define RDF_MCP_API_VERSION ((uint32_t)((RDF_MCP_API_VERSION_MAJOR << 16) | RDF_MCP_API_VERSION_MINOR))

/*
 * RDF_MCP_API: define RDF_MCP_DLL_EXPORTS when building a DLL, RDF_MCP_DLL when using one;
 * leave both undefined for the static library.
 */
#if defined(_WIN32) && defined(RDF_MCP_DLL_EXPORTS)
#define RDF_MCP_API __declspec(dllexport)
#elif defined(_WIN32) && defined(RDF_MCP_DLL)
#define RDF_MCP_API __declspec(dllimport)
#else
#define RDF_MCP_API
#endif

#if defined(_WIN32)
#define RDF_MCP_CALL __cdecl
#else
#define RDF_MCP_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

    typedef int32_t RDF_MCP_Result;

    enum
    {
        RDF_MCP_OK = 0,
        RDF_MCP_INVALID_ARGUMENT = 1,    /* null pointer, bad size or flags, unknown name */
        RDF_MCP_OUT_OF_MEMORY = 2,
        RDF_MCP_INTERNAL_ERROR = 3,      /* unexpected failure inside the library */
        RDF_MCP_NOT_IMPLEMENTED = 4,     /* the feature is not available in this program */
        RDF_MCP_VERSION_MISMATCH = 5,    /* the library does not support the API version the client was built with */
        RDF_MCP_BIND_FAILED = 6,         /* the transport cannot listen on the requested port (in use, not permitted) */
        RDF_MCP_BUFFER_TOO_SMALL = 7,    /* the client buffer is too small; the required size is returned */
        RDF_MCP_UNAVAILABLE = 8,         /* host callback: the operation is not possible now (no model, no view, busy) */
        RDF_MCP_NOT_FOUND = 9            /* host callback: the named object does not exist */
    };

    /*
     * Host callbacks (ADR-0019, ADR-0020, ADR-0021): lets an embedding host (a viewer) give the tools access to its
     * own state: the models it has open and its camera. The library never calls the host from its own threads
     * directly: every callback except `execute` is called only from inside a task that the library gave to
     * `execute`, and `execute` must run that task on the thread that owns the host state (the UI thread).
     *
     * Rules for all callbacks:
     *  - Return RDF_MCP_OK, or an error code (RDF_MCP_UNAVAILABLE, RDF_MCP_NOT_FOUND, RDF_MCP_INVALID_ARGUMENT,
     *    RDF_MCP_INTERNAL_ERROR; any other non-OK value is treated as RDF_MCP_INTERNAL_ERROR). On error the callback
     *    may write a short NUL-terminated UTF-8 message to `error` (capacity `errorCapacity` bytes) that is shown to
     *    the MCP client. Never throw or longjmp out of a callback.
     *  - The library holds none of its own locks while a callback runs, so a callback may call back into
     *    RDF_MCP_* functions except RDF_MCP_HttpStop for the same server.
     *  - userData is the pointer passed in the struct; it must stay valid until RDF_MCP_HttpStop returns.
     *  - Calls on one server may overlap: `execute` may be called from several library threads at once.
     */

    /* A unit of work given to `execute`. */
    typedef void (RDF_MCP_CALL* RDF_MCP_HostTask)(void* taskContext);

    /*
     * Runs task(taskContext) on the host thread that owns the host state, and returns after the task has finished.
     * Return RDF_MCP_OK only if the task has run to completion. Any other value means the task has NOT run and will
     * not run later (for example, the host is shutting down or the task could not be queued): the library then
     * forgets the task and its context. The host must never leave a task pending after it returns non-OK.
     * The host may bound its wait; on timeout it must either cancel the task and return non-OK, or keep waiting
     * (if the task has already started).
     * Calling the host thread's own functions from `execute` is a host choice; if `execute` is already on the
     * host thread it may run the task inline.
     */
    typedef RDF_MCP_Result (RDF_MCP_CALL* RDF_MCP_HostExecuteFn)(void* userData, RDF_MCP_HostTask task, void* taskContext,
                                                                  char* error, size_t errorCapacity);

    /* Receives one model per call from listModels; `model` is the engine's SdaiModel handle, path may be empty. */
    typedef void (RDF_MCP_CALL* RDF_MCP_HostModelSink)(void* sinkContext, SdaiModel model, const char* path);

    /* Reports every model the host has open (all its SdaiModel handles), by calling `sink` once per model. */
    typedef RDF_MCP_Result (RDF_MCP_CALL* RDF_MCP_HostListModelsFn)(void* userData, RDF_MCP_HostModelSink sink, void* sinkContext,
                                                                     char* error, size_t errorCapacity);

    /* Opens the file in the host (the viewer shows it) and returns its SdaiModel handle. path: UTF-8. */
    typedef RDF_MCP_Result (RDF_MCP_CALL* RDF_MCP_HostOpenModelFn)(void* userData, const char* path, SdaiModel* model,
                                                                    char* error, size_t errorCapacity);

    /* Closes a model that the host has open (it may refuse). */
    typedef RDF_MCP_Result (RDF_MCP_CALL* RDF_MCP_HostCloseModelFn)(void* userData, SdaiModel model,
                                                                     char* error, size_t errorCapacity);

    enum
    {
        RDF_MCP_CAMERA_PERSPECTIVE = 1,
        RDF_MCP_CAMERA_ORTHOGONAL = 2
    };

    /*
     * Camera in BCF terms (BCF-XML / BCF-API): metres, degrees, model global coordinates; which axis is "up" is the
     * host's choice. direction and upVector are unit vectors, perpendicular to each other.
     */
    typedef struct RDF_MCP_HostCamera
    {
        uint32_t structSize;       /* sizeof(RDF_MCP_HostCamera), set by the library */
        uint32_t kind;             /* RDF_MCP_CAMERA_PERSPECTIVE or RDF_MCP_CAMERA_ORTHOGONAL */
        double viewPoint[3];
        double direction[3];
        double upVector[3];
        double fieldOfView;        /* degrees, perspective only (0 < value < 180) */
        double viewToWorldScale;   /* orthogonal only: world metres in the view height (> 0) */
        double aspectRatio;        /* width / height; 0 = keep the current aspect ratio (setCamera) */
    } RDF_MCP_HostCamera;

    typedef RDF_MCP_Result (RDF_MCP_CALL* RDF_MCP_HostGetCameraFn)(void* userData, RDF_MCP_HostCamera* camera,
                                                                    char* error, size_t errorCapacity);
    typedef RDF_MCP_Result (RDF_MCP_CALL* RDF_MCP_HostSetCameraFn)(void* userData, const RDF_MCP_HostCamera* camera,
                                                                    char* error, size_t errorCapacity);

    /*
     * The callbacks of the host. The library copies the struct (not the pointed-to data) in
     * RDF_MCP_RunStdio / RDF_MCP_HttpStart.
     *
     * structSize: sizeof(RDF_MCP_HostCallbacks) of the header the host was built with. The library uses an entry only
     *             if it lies completely inside structSize, so a host built with an older header is still valid; a larger
     *             structSize (a newer host) is accepted too. The smallest valid structSize ends right after `execute`.
     * flags:      reserved, must be 0.
     * execute:    required.
     * The other callbacks are optional (NULL = the host does not offer that): the library enables a viewer feature
     * only if its callbacks are present (open/close models by the host, camera tools, listing the host's models).
     */
    typedef struct RDF_MCP_HostCallbacks
    {
        uint32_t structSize;
        uint32_t flags;
        void* userData;
        RDF_MCP_HostExecuteFn execute;
        RDF_MCP_HostListModelsFn listModels;
        RDF_MCP_HostOpenModelFn openModel;
        RDF_MCP_HostCloseModelFn closeModel;
        RDF_MCP_HostGetCameraFn getCamera;
        RDF_MCP_HostSetCameraFn setCamera;
    } RDF_MCP_HostCallbacks;

    /* Library version as "major.minor.patch" (static string, never freed). */
    RDF_MCP_API const char* RDF_MCP_CALL RDF_MCP_GetVersionString(void);

    /* Library version as number (RDF_MCP_API_VERSION). */
    RDF_MCP_API uint32_t RDF_MCP_CALL RDF_MCP_GetApiVersion(void);

    /* Static, human-readable text for a result code (never freed). */
    RDF_MCP_API const char* RDF_MCP_CALL RDF_MCP_ResultToString(RDF_MCP_Result result);

    /*
     * Enables a built-in toolset by name for the servers that RDF_MCP_RunStdio and RDF_MCP_HttpStart create afterwards
     * (servers that are already running keep the tools they were created with). Call it before starting a transport.
     * Without any call a server offers the diagnostic tools only (plus the viewer camera tools if the host provides
     * getCamera / setCamera: they are not a toolset, they are enabled by passing the host callbacks; the models of the
     * viewer and viaHost are part of the "SDAI" tools).
     *
     * Toolsets:
     *   "SDAI"  the STEP model tools open_model, close_model, list_models and list_entities (IFC and STEP AP242 files,
     *               through ifcEngine; ifcengine.dll must be next to the host at run time).
     *
     * name: NUL-terminated UTF-8, matched exactly (case-sensitive: "sdai" is unknown).
     * Calling it again for a name that is already enabled is not an error. May be called from any thread.
     * Returns RDF_MCP_OK, or RDF_MCP_INVALID_ARGUMENT for a NULL, empty or unknown name.
     *
     * Linking (ADR-0018): the toolsets are always part of RDF.MCP.lib, so every host that links it also links
     * ifcengine.lib and has to deliver
     * ifcengine.dll next to the module, even if it never enables a toolset.
     * Compiling a host also needs the ifcEngine headers for SdaiModel; define WIN64 for x64 (ADR-0022).
     */
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_EnableToolset(const char* name);

    /* Options of RDF_MCP_RunStdio. */
    typedef struct RDF_MCP_StdioOptions
    {
        uint32_t structSize; /* sizeof(RDF_MCP_StdioOptions), set by the client */
        uint32_t flags;      /* reserved, must be 0 */
    } RDF_MCP_StdioOptions;

    /*
     * Runs the MCP stdio server (newline-delimited JSON-RPC on the process stdin and stdout) with the built-in
     * diagnostic tools and the toolsets enabled with RDF_MCP_EnableToolset. Blocks until the client closes its end (end of input on stdin), which is the stdio way
     * to stop; there is no separate stop function.
     *
     * Intended for a process dedicated to the stdio protocol (RDF.MCP.exe): it switches stdin and stdout to binary
     * mode and writes only protocol messages to stdout; diagnostics go to stderr. Do not call it from a GUI host.
     *
     * apiVersion: the client passes RDF_MCP_API_VERSION; a different major or a newer minor than the library
     *             supports gives RDF_MCP_VERSION_MISMATCH.
     * options:    may be NULL for the defaults; otherwise structSize must be set and flags must be 0
     *             (RDF_MCP_INVALID_ARGUMENT).
     * host:       the host callbacks (RDF_MCP_HostCallbacks), or NULL when there is no host (a dedicated process such as
     *             RDF_MCP.exe). The struct is copied; userData must stay valid until the function returns.
     * apiVersion is checked before anything else, so a client built with an older major gets
     * RDF_MCP_VERSION_MISMATCH without its other arguments being read.
     * Returns RDF_MCP_OK when the session ended normally, RDF_MCP_INTERNAL_ERROR when reading or writing failed,
     * RDF_MCP_INVALID_ARGUMENT for bad options or host callbacks.
     */
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_RunStdio(uint32_t apiVersion, const RDF_MCP_StdioOptions* options, const RDF_MCP_HostCallbacks* host);

    /*
     * Embedded HTTP server (MCP over HTTP, ADR-0007), for hosts such as ifcViewer.
     *
     * The server listens on 127.0.0.1 only and serves the endpoint POST /mcp. Every request must carry
     * "Authorization: Bearer <token>" (otherwise 401); a request with an Origin header that is not in the allowed
     * origins is refused with 403 (requests without Origin, i.e. non-browser clients, are accepted).
     *
     * The server runs on threads owned by the library. It calls the host only through the callbacks passed to
     * RDF_MCP_HttpStart (if any), always inside a task given to `execute`. It can be started and stopped
     * any number of times, on any thread of the host. Start returns a handle, stop ends the server, joins all its
     * threads and frees the handle. Several servers (several handles) may run in one process.
     */
    typedef struct RDF_MCP_HttpServer* RDF_MCP_HttpServerHandle; /* opaque handle, NULL is never a valid handle */

    /* Options of RDF_MCP_HttpStart. */
    typedef struct RDF_MCP_HttpOptions
    {
        uint32_t structSize;              /* sizeof(RDF_MCP_HttpOptions), set by the client */
        uint32_t flags;                   /* reserved, must be 0 */
        uint32_t port;                    /* 0 = pick a free port (read it with RDF_MCP_HttpGetInfo), otherwise 1..65535 */
        const char* token;                /* bearer token, 16..256 printable ASCII characters without spaces;
                                             NULL or "" = the library generates a random one */
        const char* const* allowedOrigins; /* array of allowedOriginCount UTF-8 strings, exact Origin values such as
                                             "https://example.com:8080" (compared case-insensitively); may be NULL if the count is 0.
                                             Empty: every request that has an Origin header is refused */
        size_t allowedOriginCount;
    } RDF_MCP_HttpOptions;

    enum
    {
        RDF_MCP_HTTP_STOPPED = 0, /* the listener ended by itself; call RDF_MCP_HttpStop to free the handle */
        RDF_MCP_HTTP_RUNNING = 1
    };

    /* Output of RDF_MCP_HttpGetInfo. */
    typedef struct RDF_MCP_HttpInfo
    {
        uint32_t structSize; /* sizeof(RDF_MCP_HttpInfo), set by the client */
        uint32_t state;      /* RDF_MCP_HTTP_RUNNING or RDF_MCP_HTTP_STOPPED */
        uint32_t port;       /* the port the server listens on (the chosen one when 0 was requested) */
    } RDF_MCP_HttpInfo;

    /*
     * Starts the HTTP server with the built-in diagnostic tools and the toolsets enabled with RDF_MCP_EnableToolset, and returns its handle in *server.
     *
     * apiVersion: the client passes RDF_MCP_API_VERSION (see RDF_MCP_RunStdio).
     * options:    may be NULL for the defaults (free port, generated token, no allowed origins).
     * host:       the host callbacks, or NULL (see RDF_MCP_RunStdio). With callbacks, the viewer tools are offered
     *             (ADR-0019..0021) and the callbacks must stay usable until RDF_MCP_HttpStop returns.
     * Returns RDF_MCP_OK, RDF_MCP_INVALID_ARGUMENT (bad size, flags, port, token, origins or host callbacks),
     * RDF_MCP_BIND_FAILED (the port is taken), RDF_MCP_VERSION_MISMATCH or RDF_MCP_INTERNAL_ERROR.
     * *server is written only on RDF_MCP_OK.
     */
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_HttpStart(uint32_t apiVersion, const RDF_MCP_HttpOptions* options, const RDF_MCP_HostCallbacks* host, RDF_MCP_HttpServerHandle* server);

    /*
     * Stops the server, waits for requests in progress and joins its threads, then frees the handle, which must not
     * be used afterwards. Must not run concurrently with other functions on the same handle.
     * Requests that wait for the host (`execute`) are failed first, so the host must keep running its message loop
     * or return from `execute` with an error while stop is in progress; stop may be called from the host thread.
     */
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_HttpStop(RDF_MCP_HttpServerHandle server);

    /* State and port. Functions that only read a handle may run concurrently with each other. */
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_HttpGetInfo(RDF_MCP_HttpServerHandle server, RDF_MCP_HttpInfo* info);

    /*
     * Endpoint URL ("http://127.0.0.1:<port>/mcp") and the bearer token, as NUL-terminated UTF-8 copied into the
     * client buffer. capacity is the size of the buffer in bytes including the NUL. *required receives the size
     * needed including the NUL (it may be NULL). If the buffer is too small (or NULL with capacity 0) nothing is
     * written and RDF_MCP_BUFFER_TOO_SMALL is returned, so the call can be used to query the size.
     * The token grants full access to the server: show it only to the user who enabled the server.
     */
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_HttpGetUrl(RDF_MCP_HttpServerHandle server, char* buffer, size_t capacity, size_t* required);
    RDF_MCP_API RDF_MCP_Result RDF_MCP_CALL RDF_MCP_HttpGetToken(RDF_MCP_HttpServerHandle server, char* buffer, size_t capacity, size_t* required);

#ifdef __cplusplus
}
#endif

#endif
