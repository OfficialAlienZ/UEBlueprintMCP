// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "HAL/Runnable.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

// Forward declarations
class UMCPBridge;

/**
 * FMCPServer
 *
 * TCP server that accepts connections from MCP clients and routes
 * commands to the Bridge for execution.
 *
 * Key differences from original UnrealMCP:
 * - Persistent connections (socket stays open between commands)
 * - Each client is served on its own thread, so a stale client never blocks new ones
 * - ping/close commands handled without game thread
 * - Timeout handling for stale connections
 */
class UEBLUEPRINTMCP_API FMCPServer : public FRunnable
{
public:
	FMCPServer(UMCPBridge* InBridge, int32 InPort = 55557);
	virtual ~FMCPServer();

	/** Start the server thread */
	bool Start();

	/** Stop the server thread */
	void Stop();

	/** Check if server is running */
	bool IsRunning() const { return bIsRunning; }

	// =========================================================================
	// FRunnable Interface
	// =========================================================================

	virtual bool Init() override;
	virtual uint32 Run() override;
	virtual void Exit() override;

private:
	/** Serve one accepted client on its own thread, then close its socket */
	void ServeClient(FSocket* ClientSocket);

	/** Handle a single client connection */
	void HandleClient(FSocket* ClientSocket);

	/** Receive a message from client (length-prefixed JSON) */
	bool ReceiveMessage(FSocket* ClientSocket, FString& OutMessage);

	/** Send a response to client (length-prefixed JSON) */
	bool SendResponse(FSocket* ClientSocket, const FString& Response);

	/** Handle ping command (no game thread needed) */
	FString HandlePing();

	/** Handle close command */
	void HandleClose(FSocket* ClientSocket);

	/** Handle get_context command (no game thread needed) */
	FString HandleGetContext();

	/** Execute command on game thread and get response */
	FString ExecuteOnGameThread(const FString& CommandType, TSharedPtr<FJsonObject> Params);

	/**
	 * Run Work on the game thread and wait up to TimeoutSeconds.
	 * On timeout returns an error_type=timeout JSON response. If the task has not started yet
	 * it is cancelled so it will not run later; if it is already running it cannot be
	 * interrupted and the response says so.
	 */
	FString RunOnGameThread(const FString& Label, double TimeoutSeconds, TFunction<FString(UMCPBridge*)> Work);

	/** The bridge that owns this server */
	UMCPBridge* Bridge;

	/** Listener socket */
	FSocket* ListenerSocket;

	/** Port to listen on */
	int32 Port;

	/** Server thread */
	FRunnableThread* Thread;

	/** Flag to signal thread to stop */
	TAtomic<bool> bShouldStop;

	/** One-shot guard: Stop() must execute exactly once (re-entrancy / double delete protection) */
	TAtomic<bool> bStopCalled{false};

	/** Flag indicating if server is running */
	TAtomic<bool> bIsRunning;

	/** Sockets of clients currently being served. Guarded by ClientSocketsLock. */
	TArray<FSocket*> ActiveClientSockets;
	FCriticalSection ClientSocketsLock;

	/** Idle timeout in seconds (only counts received messages; dead peers are caught earlier by the EOF check) */
#if PLATFORM_MAC
	static constexpr float ConnectionTimeout = 300.0f;
#else
	static constexpr float ConnectionTimeout = 60.0f;
#endif

	/** Game-thread timeout for get_context, in seconds */
	static constexpr double ContextTimeoutSeconds = 10.0;

	/** Receive buffer size */
	static constexpr int32 RecvBufferSize = 1024 * 1024;  // 1MB
};
