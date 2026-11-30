// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "MapManager.h"
#include "Nodes/MapNode.h"
#include "UObject/Object.h"
#include "MapGenerator.generated.h"

/**
 * 
 */
UCLASS()
class THEHUNT_API UMapGenerator : public UObject
{
	GENERATED_BODY()

public:

	void Initialize(const FMapGeneratorSettings& InSettings);

	void GenerateMap(
			TArray<TArray<int32>>& OutAllPaths,
			TMap<int32, AMapNode*>& OutMapGraph,
			TArray<FVector2D>& OutVegetationPoints,
			TArray<FVector2D>& OutHousePoints,
			TArray<FVector2D>& OutRuinPoints,
			UWorld* World,
			FVector ActorLocation,
			TSubclassOf<AMapNode> MapNodeClass,
			AActor* Owner);

	TArray<FVector2D> PoissonDiskSample(FVector2D BoundingBox, float MinDist, float SamplesBeforeRejection);
	TArray<FVector2D> PoissonDiskSample(
		FVector2D BoundingBox,
		float MinDist,
		float SamplesBeforeRejection,
		TArray<FVector2D>& SamplePoints,
		float MinRadiusFromSample,
		TArray<TPair<FVector2D, FVector2D>> PathSegments,
		float PathClearanceRadius,
		float LargeObjectChance,
		float LargeObjectRadius,
		TArray<FVector2D>& OutLargeObjectPoints,
		float RuinChance,
		float RuinRadius,
		TArray<FVector2D>& OutRuinPoints);

	TArray<TPair<int32, int32>> BuildDelaunayConnections(TArray<FVector2D>& Points);

	TArray<int32> AStar(TArray<TPair<int32, int32>> Edges, TArray<FVector2D>& Points, FVector2D BoundingBox, TArray<int32> ForcedPoints);

	TMap <int32, TArray<int32>> GetNodesAndTheirConnections(TArray<TPair<int32, int32>> Edges);

	TArray<TArray<int32>> GeneratePaths(TArray<TPair<int32, int32>> Edges, TArray<FVector2D>& Points, FVector2D BoundingBox, int32 NumPaths, int32 MinConvergencePoints = 2, int32 MaxConvergencePoints = 4, int32 MinRemovedPoints = 6, int32 MaxRemovedPoints = 10);

	TMap<int32, AMapNode*> BuildMapGraph(TArray<TArray<int32>>& AllPaths, TArray<FVector2D>& Points, UWorld* World, FVector Origin,TSubclassOf<AMapNode> NodeClass, AActor* Owner);

	void GetStartAndEndPoint(int32& StartPointIndex, int32& EndPointIndex, FVector2D BoundingBox, TArray<FVector2D>& Points);
private:
	bool IsValid(FVector2D BoundingBox, FVector2D Candidate, TArray<FVector2D>& Points, float MinDistance);

	/** Clears Grid and sizes it for MinDist (cell = MinDist / sqrt(2)). Also sets CellSize. */
	void InitGrid(FVector2D BoundingBox, float MinDist);

	/** Foliage check: false if the candidate is too close to a path node, a path segment or a house. */
	bool IsClearOfPathsAndHouses(const FVector2D& Candidate, float Distance, bool bIsBigObject,
		const TArray<FVector2D>& PathNodes, float MinRadiusFromPathNode,
		const TArray<TPair<FVector2D, FVector2D>>& PathSegments, float PathClearanceRadius,
		const TArray<FVector2D>& LargeObjectPoints, float LargeObjectRadius) const;

	/** Unique node positions + line segments of all paths (used to keep foliage off the paths). */
	void CollectPathGeometry(const TArray<TArray<int32>>& AllPaths, const TArray<FVector2D>& Points,
		TArray<FVector2D>& OutNodePositions, TArray<TPair<FVector2D, FVector2D>>& OutSegments) const;

	/** Removes vegetation inside the house / ruin clearance radius. */
	void RemoveVegetationNearStructures(TArray<FVector2D>& VegetationPoints,
		const TArray<FVector2D>& HousePoints, const TArray<FVector2D>& RuinPoints) const;

	/** One A* search between two waypoints. OutSegment excludes SegmentStart. False if unreachable. */
	bool FindPathSegment(const TMap<int32, TArray<int32>>& Graph, const TArray<FVector2D>& Points,
		int32 SegmentStart, int32 SegmentEnd, TArray<int32>& OutSegment);

	/** Point in PathGrid row Row closest to Target, searching outwards from the centre column. -1 if none. */
	int32 FindClosestPointInRow(int32 Row, int32 GridWidth, const FVector2D& Target, const TArray<FVector2D>& Points) const;

	/** Random interior nodes of the first path that every later path is forced through. */
	TArray<int32> PickConvergencePoints(const TArray<int32>& Path, int32 MinConvergencePoints, int32 MaxConvergencePoints) const;

	/** Random interior nodes (not convergence points) to cut out of the graph after a path. */
	TSet<int32> PickNodesToRemove(const TArray<int32>& Path, const TArray<int32>& ConvergencePoints,
		int32 MinRemovedPoints, int32 MaxRemovedPoints) const;

	/** Returns the node for PointIndex, spawning it first if it doesn't exist yet. */
	AMapNode* FindOrSpawnNode(TMap<int32, AMapNode*>& MapGraph, int32 PointIndex, const TArray<FVector2D>& Points,
		UWorld* World, FVector Origin, TSubclassOf<AMapNode> NodeClass);

	FMapGeneratorSettings Settings;

	float CellSize;
	TMap<TPair<int32, int32>, int32> EdgeUsage;
	TArray<TArray<int32>> Grid;
	TSet<int32> FirstPathNodes;

	TArray<TArray<int32>> PathGrid;
	float PathCellSize;
};
