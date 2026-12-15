// Copyright (c) 2025 zolnoor. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "EditorAction.h"

#if MCP_WITH_COLLISION_ANALYZER

/**
 * FGetCollisionAnalyzerStatusAction
 *
 * Report whether the Collision Analyzer is recording and how many queries it holds.
 * Recording is started and stopped with the Record button in the Collision Analyzer window (open_collision_analyzer).
 *
 * Returns: is_recording, recorded_queries
 */
class UEBLUEPRINTMCP_API FGetCollisionAnalyzerStatusAction : public FEditorAction
{
public:
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual FString GetActionName() const override { return TEXT("get_collision_analyzer_status"); }
	virtual bool RequiresSave() const override { return false; }
};

/**
 * FQueryCollisionAnalyzerAction
 *
 * Read the queries recorded by the Collision Analyzer (raycasts, sweeps and overlaps with their hit results).
 * Read-only; works while recording and after recording stopped. Queries are returned in recording order.
 *
 * Filters (all optional, combined with AND):
 *   - type:        "raycast" | "geom_sweep" | "geom_overlap"
 *   - channel:     collision channel name, e.g. "ECC_Visibility" (the query's trace channel)
 *   - actor:       case-insensitive substring of a hit actor's label or name
 *   - has_hits:    true = only queries with at least one blocking or overlapping hit; false = only queries without
 *   - min_cpu_ms:  only queries that took at least this many milliseconds
 *   - frame_min / frame_max: inclusive recorded frame range
 *
 * Paging: limit (default 50, max 500), offset (default 0).
 *   - max_hits (default 8): hits returned per query; hit_count always reports the full number.
 *   - summary (default false): return aggregate counts (by type and channel, total CPU time, frame range)
 *     over the matched queries instead of the query list.
 *
 * Returns: is_recording, total_recorded, matched, returned, offset, and either "queries" or "summary".
 */
class UEBLUEPRINTMCP_API FQueryCollisionAnalyzerAction : public FEditorAction
{
public:
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual FString GetActionName() const override { return TEXT("query_collision_analyzer"); }
	virtual bool RequiresSave() const override { return false; }
};

/**
 * FOpenCollisionAnalyzerAction
 *
 * Open (or focus) the Collision Analyzer window, where the Record button starts and stops recording
 * and the Save / Load buttons manage recorded sessions.
 *
 * Returns: opened
 */
class UEBLUEPRINTMCP_API FOpenCollisionAnalyzerAction : public FEditorAction
{
public:
	virtual TSharedPtr<FJsonObject> ExecuteInternal(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context) override;

protected:
	virtual bool Validate(const TSharedPtr<FJsonObject>& Params, FMCPEditorContext& Context, FString& OutError) override;
	virtual FString GetActionName() const override { return TEXT("open_collision_analyzer"); }
	virtual bool RequiresSave() const override { return false; }
};

#endif // MCP_WITH_COLLISION_ANALYZER
