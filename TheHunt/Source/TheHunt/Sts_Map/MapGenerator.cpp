// Fill out your copyright notice in the Description page of Project Settings.


#include "Sts_Map/MapGenerator.h"

#include "MathUtil.h"
#include "AnimNodes/AnimNode_SequenceEvaluator.h"
#include "CompGeom/Delaunay2.h"

void UMapGenerator::Initialize(const FMapGeneratorSettings& InSettings)
{
	Settings = InSettings;
}

/*
 * Full map pipeline:
 * 1. Poisson disk sample the path points
 * 2. Delaunay triangulate them into a graph of edges
 * 3. Run A* several times to get the paths (start at top, end at bottom)
 * 4. Poisson sample foliage / houses / ruins that keep clear of the paths
 * 5. Spawn the map node actors and connect them
 */
void UMapGenerator::GenerateMap(
	TArray<TArray<int32>>& OutAllPaths,
	TMap<int32, AMapNode*>& OutMapGraph,
	TArray<FVector2D>& OutVegetationPoints,
	TArray<FVector2D>& OutHousePoints,
	TArray<FVector2D>& OutRuinPoints,
	UWorld* World,
	FVector ActorLocation,
	TSubclassOf<AMapNode> MapNodeClass,
	AActor* Owner)
{
	// Points
	TArray<FVector2D> Points = PoissonDiskSample(Settings.BoardSize, Settings.MinDistancePath, Settings.SamplesBeforeRejectionPath);

	// Keep a copy of the path grid, the foliage sampling below overwrites Grid / CellSize
	PathGrid = Grid;
	PathCellSize = CellSize;

	// Delaunay
	TArray<TPair<int32, int32>> Edges = BuildDelaunayConnections(Points);

	// Paths
	OutAllPaths = GeneratePaths(Edges, Points, Settings.BoardSize,
		Settings.NumberOfPaths,
		Settings.MinConvergencePoints, Settings.MaxConvergencePoints,
		Settings.MinRemovedPoints, Settings.MaxRemovedPoints);

	// Collect path node positions and segments for foliage exclusion
	TArray<FVector2D> PathNodePositions;
	TArray<TPair<FVector2D, FVector2D>> PathSegments;
	CollectPathGeometry(OutAllPaths, Points, PathNodePositions, PathSegments);

	// Foliage
	OutVegetationPoints = PoissonDiskSample(
		Settings.BoardSize, Settings.MinDistFoliage, Settings.SamplesBeforeRejectionFoliage,
		PathNodePositions, Settings.NodeClearanceRadius,
		PathSegments, Settings.PathClearanceRadius,
		Settings.LargeObjectSpawnChance, Settings.LargeObjectClearanceRadius,
		OutHousePoints,Settings.RuinsSpawnChance, 
		Settings.RuinsClearanceRadius, OutRuinPoints);

	RemoveVegetationNearStructures(OutVegetationPoints, OutHousePoints, OutRuinPoints);

	// Map graph
	OutMapGraph = BuildMapGraph(OutAllPaths, Points, World, ActorLocation, MapNodeClass, Owner);
}

void UMapGenerator::CollectPathGeometry(const TArray<TArray<int32>>& AllPaths, const TArray<FVector2D>& Points,
	TArray<FVector2D>& OutNodePositions, TArray<TPair<FVector2D, FVector2D>>& OutSegments) const
{
	// Unique node positions (paths share nodes, so go through a set first)
	TSet<int32> PathNodeIndices;
	for (const TArray<int32>& Path : AllPaths)
		for (int32 Index : Path)
			PathNodeIndices.Add(Index);

	for (int32 Index : PathNodeIndices)
		OutNodePositions.Add(Points[Index]);

	// Every consecutive pair of nodes on a path is one line segment
	for (const TArray<int32>& Path : AllPaths)
		for (int32 i = 0; i < Path.Num() - 1; i++)
			OutSegments.Add({ Points[Path[i]], Points[Path[i + 1]] });
}

void UMapGenerator::RemoveVegetationNearStructures(TArray<FVector2D>& VegetationPoints,
	const TArray<FVector2D>& HousePoints, const TArray<FVector2D>& RuinPoints) const
{
	// Remove vegetation inside house/ruin radius
	VegetationPoints.RemoveAll([&](const FVector2D& VP)
		{
			for (const FVector2D& HP : HousePoints)
				if (FVector2D::Distance(VP, HP) < Settings.LargeObjectClearanceRadius)
					return true;
			for (const FVector2D& RP : RuinPoints)
				if (FVector2D::Distance(VP, RP) < Settings.RuinsClearanceRadius)
					return true;
			return false;
		});
}

void UMapGenerator::InitGrid(FVector2D BoundingBox, float MinDist)
{
	// Cell size r / sqrt(2) means a cell can hold at most one point
	Grid.Empty();
	CellSize = MinDist / FMathf::Sqrt(2);

	const float GridWidth = FMathf::Ceil(BoundingBox.X / CellSize);
	const float GridHeight = FMathf::Ceil(BoundingBox.Y / CellSize);

	// Grid stores point index + 1, so 0 means "empty cell"
	for (int32 i = 0; i < GridWidth; i++)
	{
		TArray<int32> Column;
		for (int32 j = 0; j < GridHeight; j++)
			Column.Add(0);
		Grid.Add(Column);
	}
}

/*
 * Poisson disk sampling for the path points: random points that are never closer than MinDist.
 * Starts from the centre, keeps trying points in a ring (MinDist..2*MinDist) around a random
 * active point, and drops that active point after SamplesBeforeRejection failed tries.
 */
TArray<FVector2D> UMapGenerator::PoissonDiskSample(FVector2D BoundingBox, float MinDist, float SamplesBeforeRejection)
{
	InitGrid(BoundingBox, MinDist);

	TArray<FVector2D> Points;
	TArray<FVector2D> SpawnPoints;

	SpawnPoints.Add(BoundingBox / 2);
	while (SpawnPoints.Num() > 0)
	{
		int SpawnIndex = FMath::RandRange(0, SpawnPoints.Num() - 1);
		FVector2D SpawnCenter = SpawnPoints[SpawnIndex];

		bool bCandidateAccepted = false;

		for (int i = 0; i < SamplesBeforeRejection; i++)
		{
			float angle = FMath::FRand() * PI * 2;
			FVector2D Dir = FVector2D(FMath::Sin(angle), FMath::Cos(angle));
			FVector2D NewSpawnPoint = SpawnCenter + Dir * FMath::RandRange(MinDist, MinDist * 2);

			if (IsValid(BoundingBox, NewSpawnPoint, Points, MinDist))
			{
				Points.Add(NewSpawnPoint);
				SpawnPoints.Add(NewSpawnPoint);
				Grid[(int32)(NewSpawnPoint.X / CellSize)][(int32)(NewSpawnPoint.Y / CellSize)] = Points.Num();

				bCandidateAccepted = true;
				break;
			}
		}

		if (!bCandidateAccepted)
		{
			SpawnPoints.RemoveAt(SpawnIndex);
		}
	}

	return Points;
}

TArray<FVector2D> UMapGenerator::PoissonDiskSample(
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
	TArray<FVector2D>& OutRuinPoints)
{
	InitGrid(BoundingBox, MinDist);

	TArray<FVector2D> Points;
	TArray<FVector2D> SpawnPoints;

	// Grow the foliage outwards from the path nodes
	for (auto& Point : SamplePoints)
		SpawnPoints.Add(Point);

	while (SpawnPoints.Num() > 0)
	{
		int32 SpawnIndex = FMath::RandRange(0, SpawnPoints.Num() - 1);
		FVector2D SpawnCenter = SpawnPoints[SpawnIndex];
		bool bCandidateAccepted = false;

		bool bIsLargeObjectCandidate = false;
		if (FMath::FRand() < LargeObjectChance)
			bIsLargeObjectCandidate = true;
		
		bool bIsRuinCandidate = false;
		if (FMath::FRand() < RuinChance && !bIsLargeObjectCandidate)
			bIsRuinCandidate = true;

		for (int32 i = 0; i < SamplesBeforeRejection; i++)
		{
			float Angle = FMath::FRand() * PI * 2;
			FVector2D Dir = FVector2D(FMath::Sin(Angle), FMath::Cos(Angle));
			FVector2D Candidate;
			float Distance = 0;

			if (SamplePoints.Contains(SpawnCenter))
			{
				Distance = MinRadiusFromSample;
			}
			else if (bIsLargeObjectCandidate)
			{
				Distance = LargeObjectRadius;
			}
			else if (bIsRuinCandidate)
			{
				Distance = RuinRadius;
			}
			else
			{
				Distance = MinDist;
			}

			
			Candidate = SpawnCenter + Dir * FMath::RandRange(Distance, Distance * 2);

			// Too close to other foliage points or out of bounds — reject
			if (!IsValid(BoundingBox, Candidate, Points, Distance)) continue;

			// Too close to a path node, a path line or a house — reject
			const bool bIsBigObject = bIsLargeObjectCandidate || bIsRuinCandidate;
			if (!IsClearOfPathsAndHouses(Candidate, Distance, bIsBigObject,
				SamplePoints, MinRadiusFromSample, PathSegments, PathClearanceRadius,
				OutLargeObjectPoints, LargeObjectRadius)) continue;

			Points.Add(Candidate);
			SpawnPoints.Add(Candidate);

			if (bIsLargeObjectCandidate)
				OutLargeObjectPoints.Add(Candidate);

			if (bIsRuinCandidate)
				OutRuinPoints.Add(Candidate);

			int32 CellX = (int32)(Candidate.X / CellSize);
			int32 CellY = (int32)(Candidate.Y / CellSize);
			if (CellX < Grid.Num() && CellY < Grid[0].Num())
				Grid[CellX][CellY] = Points.Num();

			bCandidateAccepted = true;
			break;
		}

		if (!bCandidateAccepted)
			SpawnPoints.RemoveAt(SpawnIndex);
	}

	return Points;
}

bool UMapGenerator::IsClearOfPathsAndHouses(const FVector2D& Candidate, float Distance, bool bIsBigObject,
	const TArray<FVector2D>& PathNodes, float MinRadiusFromPathNode,
	const TArray<TPair<FVector2D, FVector2D>>& PathSegments, float PathClearanceRadius,
	const TArray<FVector2D>& LargeObjectPoints, float LargeObjectRadius) const
{
	// Path nodes: big objects (houses / ruins) need extra room, half their own radius
	for (const FVector2D& Node : PathNodes)
	{
		float DistanceToCheck = MinRadiusFromPathNode;
		if (bIsBigObject) DistanceToCheck += Distance / 2;
		if (FVector2D::Distance(Candidate, Node) < DistanceToCheck)
			return false;
	}

	// Path lines: distance to the closest point on each segment
	for (const TPair<FVector2D, FVector2D>& Segment : PathSegments)
	{
		if (FVector2D::Distance(Candidate,
			FMath::ClosestPointOnSegment2D(Candidate, Segment.Key, Segment.Value)) < PathClearanceRadius)
			return false;
	}

	// Houses already placed
	for (const FVector2D& LargeObj : LargeObjectPoints)
	{
		if (FVector2D::Distance(Candidate, LargeObj) < LargeObjectRadius)
			return false;
	}

	return true;
}

// Inside the board AND no other point within MinDist (only checks the 5x5 cells around the candidate)
bool UMapGenerator::IsValid(FVector2D BoundingBox, FVector2D Candidate, TArray<FVector2D>& Points, float MinDist)
{
	if (Candidate.X >= 0 && Candidate.X < BoundingBox.X && Candidate.Y >= 0 && Candidate.Y < BoundingBox.Y)
	{
		int CellX = (int)(Candidate.X / CellSize);
		int CellY = (int)(Candidate.Y / CellSize);

		// A point can at most be 2 grid cells away from the one we are checking it against 
		int SearchStartX = FMath::Max(0, CellX - 2);
		int SearchEndX = FMath::Min(CellX + 2, Grid.Num() - 1);
		int SearchStartY = FMath::Max(0, CellY - 2);
		int SearchEndY = FMath::Min(CellY + 2, Grid[0].Num() - 1);

		for (int x = SearchStartX; x <= SearchEndX; x++)
		{
			for (int y = SearchStartY; y <= SearchEndY; y++)
			{
				int PointIndex = Grid[x][y] - 1;
				if (PointIndex != -1)
				{
					float Distance = (Candidate - Points[PointIndex]).Length();
					if (Distance < MinDist)
					{
						return false;
					}
				}
			}
		}
		return true;
	}
	return false;
}

TArray<TPair<int32, int32>> UMapGenerator::BuildDelaunayConnections(TArray<FVector2D>& Points)
{
	UE::Geometry::FDelaunay2 Delaunay;
	bool bSuccess = Delaunay.Triangulate(Points, {});

	TArray<TPair<int32, int32>> Edges;
	if (!bSuccess) return Edges;

	// Triangles gives you FIndex3i — three point indices per triangle
	// Extract the 3 edges from each triangle
	TSet<TPair<int32, int32>> EdgeSet; // use a set to avoid duplicates

	for (UE::Geometry::FIndex3i& Tri : Delaunay.GetTriangles())
	{
		// Each triangle has 3 edges: AB, BC, CA
		TArray<TPair<int32, int32>> TriEdges = {
			{ FMath::Min(Tri.A, Tri.B), FMath::Max(Tri.A, Tri.B) },
			{ FMath::Min(Tri.B, Tri.C), FMath::Max(Tri.B, Tri.C) },
			{ FMath::Min(Tri.C, Tri.A), FMath::Max(Tri.C, Tri.A) }
		};

		for (auto& Edge : TriEdges)
			EdgeSet.Add(Edge);
	}

	for (auto& Edge : EdgeSet)
		Edges.Add(Edge);

	return Edges;
}

/*
 * Builds one full path: start (top) -> each forced point in order -> end (bottom).
 * Every leg between two waypoints is its own A* search; the legs are glued together.
 */
TArray<int32> UMapGenerator::AStar(
	TArray<TPair<int32, int32>> Edges,
	TArray<FVector2D>& Points,
	FVector2D BoundingBox,
	TArray<int32> ForcedPoints)
{
	int StartPointIndex, EndPointIndex;
	GetStartAndEndPoint(StartPointIndex, EndPointIndex, BoundingBox, Points);

	if (StartPointIndex == -1 || EndPointIndex == -1)
		return {};

	TMap<int32, TArray<int32>> Graph = GetNodesAndTheirConnections(Edges);

	TArray<int32> Waypoints;
	Waypoints.Add(StartPointIndex);
	Waypoints.Append(ForcedPoints);
	Waypoints.Add(EndPointIndex);

	TArray<int32> FullPath;

	for (int32 w = 0; w < Waypoints.Num() - 1; w++)
	{
		int32 SegmentStart = Waypoints[w];
		int32 SegmentEnd = Waypoints[w + 1];

		TArray<int32> Segment;
		if (!FindPathSegment(Graph, Points, SegmentStart, SegmentEnd, Segment))
			return {};

		// Each segment leaves out its start node (it's the previous segment's end), except the very first
		if (w == 0)
			Segment.Insert(SegmentStart, 0);

		FullPath.Append(Segment);
	}

	return FullPath;
}

bool UMapGenerator::FindPathSegment(const TMap<int32, TArray<int32>>& Graph, const TArray<FVector2D>& Points,
	int32 SegmentStart, int32 SegmentEnd, TArray<int32>& OutSegment)
{
	auto MakeEdge = [](int32 A, int32 B)
		{
			return TPair<int32, int32>(FMath::Min(A, B), FMath::Max(A, B));
		};

	TArray<int32> OpenList;
	TSet<int32> ClosedSet;
	TMap<int32, int32> CameFrom;
	TMap<int32, float> GCost;

	OpenList.Add(SegmentStart);
	GCost.Add(SegmentStart, 0.f);
	CameFrom.Add(SegmentStart, SegmentStart);

	bool bReachedEnd = false;

	while (OpenList.Num() > 0)
	{
		// Pick the open node with the lowest F = G (cost so far) + H (straight line to the end)
		int32 Current = -1;
		float BestF = FLT_MAX;

		for (int32 Node : OpenList)
		{
			float G = GCost[Node];
			float H = FVector2D::Distance(Points[Node], Points[SegmentEnd]);
			float F = G + H;

			if (F < BestF)
			{
				BestF = F;
				Current = Node;
			}
		}

		if (Current == SegmentEnd)
		{
			bReachedEnd = true;
			break;
		}

		OpenList.Remove(Current);
		ClosedSet.Add(Current);

		if (!Graph.Contains(Current)) continue;

		for (int32 Neighbor : Graph[Current])
		{
			if (ClosedSet.Contains(Neighbor)) continue;

			float Distance = FVector2D::Distance(Points[Current], Points[Neighbor]);

			// EdgeUsage / FirstPathNodes are never filled right now, so Penalty and Attraction stay 0
			TPair<int32, int32> Edge = MakeEdge(Current, Neighbor);
			float Usage = EdgeUsage.Contains(Edge) ? EdgeUsage[Edge] : 0.f;

			float Penalty = Usage * 25.f;        
			float Attraction = FirstPathNodes.Contains(Neighbor) ? 40.f : 0.f;

			float NewG = GCost[Current]
				+ Distance
				+ Penalty
				- Attraction;

			// Found a cheaper way to reach Neighbor: remember it
			if (!GCost.Contains(Neighbor) || NewG < GCost[Neighbor])
			{
				GCost.Add(Neighbor, NewG);
				CameFrom.Add(Neighbor, Current);

				if (!OpenList.Contains(Neighbor))
					OpenList.Add(Neighbor);
			}
		}
	}

	if (!bReachedEnd)
		return false;

	// Walk back from the end through CameFrom to rebuild the path (start node not included)
	int32 Current = SegmentEnd;
	while (Current != SegmentStart)
	{
		OutSegment.Insert(Current, 0);
		Current = CameFrom[Current];
	}

	return true;
}

/*
 * Start = point in the top row of the path grid closest to the top centre.
 * End   = point in the bottom row closest to the bottom centre.
 * Both stay -1 if nothing is found.
 */
void UMapGenerator::GetStartAndEndPoint(int32& StartPointIndex, int32& EndPointIndex, FVector2D BoundingBox, TArray<FVector2D>& Points)
{
	StartPointIndex = -1;
	EndPointIndex = -1;

	const int32 GridWidth = FMath::CeilToInt(BoundingBox.X / PathCellSize);
	const int32 GridHeight = FMath::CeilToInt(BoundingBox.Y / PathCellSize);

	if (PathGrid.Num() == 0 || GridWidth <= 0 || GridHeight <= 0) return;
	if (GridWidth / 2 >= PathGrid.Num()) return;
	if (GridHeight - 1 >= PathGrid[0].Num()) return;

	// Start: top row
	StartPointIndex = FindClosestPointInRow(GridHeight - 1, GridWidth, FVector2D(BoundingBox.X / 2.f, BoundingBox.Y), Points);

	// End: bottom row
	EndPointIndex = FindClosestPointInRow(0, GridWidth, FVector2D(BoundingBox.X / 2.f, 0.f), Points);
}

int32 UMapGenerator::FindClosestPointInRow(int32 Row, int32 GridWidth, const FVector2D& Target, const TArray<FVector2D>& Points) const
{
	const int32 CenterX = GridWidth / 2;

	// The centre cell has a point: use it
	if (PathGrid[CenterX][Row] != 0)
		return PathGrid[CenterX][Row] - 1;

	// Otherwise walk outwards from the centre, one column left and one right per step
	int32 BestPointIndex = -1;
	float ClosestDistance = FLT_MAX;

	for (int i = 1; i < GridWidth; i++)
	{
		int LeftX = CenterX - i;
		int RightX = CenterX + i;

		if (LeftX >= 0 && PathGrid[LeftX][Row] != 0)
		{
			int32 PointIndex = PathGrid[LeftX][Row] - 1;
			float Dist = FVector2D::Distance(Points[PointIndex], Target);
			if (Dist < ClosestDistance)
			{
				ClosestDistance = Dist;
				BestPointIndex = PointIndex;
			}
		}

		if (RightX < GridWidth && PathGrid[RightX][Row] != 0)
		{
			int32 PointIndex = PathGrid[RightX][Row] - 1;
			float Dist = FVector2D::Distance(Points[PointIndex], Target);
			if (Dist < ClosestDistance)
			{
				ClosestDistance = Dist;
				BestPointIndex = PointIndex;
			}
		}

		// Stop early once the next columns are further away than the best point found
		float NextCellDist = (i + 1) * PathCellSize;
		if (BestPointIndex != -1 && NextCellDist > ClosestDistance)
			break;
	}

	return BestPointIndex;
}

TMap<int32, TArray<int32>> UMapGenerator::GetNodesAndTheirConnections(TArray<TPair<int32, int32>> Edges)
{
	TMap<int32, TArray<int32>> AdjacencyList;

	for (auto& Edge : Edges)
	{
		AdjacencyList.FindOrAdd(Edge.Key).Add(Edge.Value);
		AdjacencyList.FindOrAdd(Edge.Value).Add(Edge.Key); // undirected so add both directions
	}

	return AdjacencyList;
}

/*
 * Runs A* NumPaths times. After each path, some of its interior nodes are removed from the graph
 * so the next path has to take a different route. Convergence points (picked from the first path)
 * are never removed and every later path is forced through them, so paths split and merge again.
 */
TArray<TArray<int32>> UMapGenerator::GeneratePaths(TArray<TPair<int32, int32>> Edges, TArray<FVector2D>& Points, FVector2D BoundingBox, int32 NumPaths, int32 MinConvergencePoints, int32 MaxConvergencePoints, int32 MinRemovedPoints, int32 MaxRemovedPoints)
{
	TArray<TArray<int32>> AllPaths;
	EdgeUsage.Empty();
	FirstPathNodes.Empty();

	if (NumPaths <= 0) return AllPaths;

	TArray<TPair<int32, int32>> RemainingEdges = Edges;
	TArray<int32> ConvergencePoints;

	for (int32 p = 0; p < NumPaths; p++)
	{
		TArray<int32> Path = AStar(RemainingEdges, Points, BoundingBox, ConvergencePoints);
		if (Path.Num() == 0) break;

		AllPaths.Add(Path);

		// Pick convergence points from first path
		if (p == 0)
			ConvergencePoints = PickConvergencePoints(Path, MinConvergencePoints, MaxConvergencePoints);

		TSet<int32> NodesToRemove = PickNodesToRemove(Path, ConvergencePoints, MinRemovedPoints, MaxRemovedPoints);

		// Drop every edge touching a removed node
		RemainingEdges = RemainingEdges.FilterByPredicate([&](const TPair<int32, int32>& Edge)
			{
				return !NodesToRemove.Contains(Edge.Key) && !NodesToRemove.Contains(Edge.Value);
			});

		UE_LOG(LogTemp, Log, TEXT("Path %i: %i convergence points, %i nodes removed"), p, ConvergencePoints.Num(), NodesToRemove.Num());
	}

	return AllPaths;
}

TArray<int32> UMapGenerator::PickConvergencePoints(const TArray<int32>& Path, int32 MinConvergencePoints, int32 MaxConvergencePoints) const
{
	TArray<int32> ConvergencePoints;

	int32 EligibleCount = FMath::Max(0, Path.Num() - 2); // interior nodes
	int32 TargetConvergence = FMath::Min(MinConvergencePoints, EligibleCount);

	// Each interior node has a 30% chance; retry until we have at least the minimum
	int32 SafetyCounter = 0;
	while (ConvergencePoints.Num() < TargetConvergence && SafetyCounter < 1000)
	{
		ConvergencePoints.Empty();
		for (int32 i = 1; i < Path.Num() - 1; i++)
		{
			if (ConvergencePoints.Num() >= MaxConvergencePoints) break;
			if (FMath::FRand() < 0.3f)
				ConvergencePoints.Add(Path[i]);
		}
		SafetyCounter++;
	}

	return ConvergencePoints;
}

TSet<int32> UMapGenerator::PickNodesToRemove(const TArray<int32>& Path, const TArray<int32>& ConvergencePoints,
	int32 MinRemovedPoints, int32 MaxRemovedPoints) const
{
	// Interior nodes that aren't convergence points can be removed
	TArray<int32> EligibleNodes;
	for (int32 i = 1; i < Path.Num() - 1; i++)
		if (!ConvergencePoints.Contains(Path[i]))
			EligibleNodes.Add(Path[i]);

	TSet<int32> NodesToRemove;

	if (EligibleNodes.Num() >= MinRemovedPoints)
	{
		// Each eligible node has a 40% chance; retry until we have at least the minimum
		int32 RemoveSafety = 0;
		while (NodesToRemove.Num() < MinRemovedPoints && RemoveSafety++ < 1000)
		{
			NodesToRemove.Empty();
			for (int32 Node : EligibleNodes)
			{
				if (NodesToRemove.Num() >= MaxRemovedPoints) break;
				if (FMath::FRand() < 0.4f)
					NodesToRemove.Add(Node);
			}
			RemoveSafety++;
		}
	}
	else
	{
		// Not enough eligible nodes — remove all of them
		for (int32 Node : EligibleNodes)
			NodesToRemove.Add(Node);
	}

	return NodesToRemove;
}

/*
 * Spawns one AMapNode per path point (only once, paths share points) and links
 * each node to the next node on every path it's part of.
 */
TMap<int32, AMapNode*> UMapGenerator::BuildMapGraph(TArray<TArray<int32>>& AllPaths, TArray<FVector2D>& Points,
	UWorld* World, FVector Origin, TSubclassOf<AMapNode> NodeClass, AActor* Owner)
{
	TMap<int32, AMapNode*> MapGraph;

	for (TArray<int32>& Path : AllPaths)
	{
		for (int32 i = 0; i < Path.Num() - 1; i++)
		{
			AMapNode* FromNode = FindOrSpawnNode(MapGraph, Path[i], Points, World, Origin, NodeClass);
			AMapNode* ToNode = FindOrSpawnNode(MapGraph, Path[i + 1], Points, World, Origin, NodeClass);

			// Wire the connection
			if (!FromNode->NextNodes.Contains(ToNode))
				FromNode->NextNodes.Add(ToNode);
		}
	}

	return MapGraph;
}

AMapNode* UMapGenerator::FindOrSpawnNode(TMap<int32, AMapNode*>& MapGraph, int32 PointIndex, const TArray<FVector2D>& Points,
	UWorld* World, FVector Origin, TSubclassOf<AMapNode> NodeClass)
{
	if (AMapNode** Existing = MapGraph.Find(PointIndex))
		return *Existing;

	FVector WorldPos = FVector(Points[PointIndex].X, Points[PointIndex].Y, 0.f) + Origin;
	AMapNode* Node = World->SpawnActor<AMapNode>(NodeClass, WorldPos, FRotator::ZeroRotator);
	Node->PointIndex = PointIndex;
	MapGraph.Add(PointIndex, Node);
	return Node;
}
