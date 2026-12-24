#include "AI/BFNavGrid.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerStart.h"
#include "World/BFBomb.h"
#include "World/BFDefuser.h"
#include "World/BFDoor.h"
#include "World/BFMapInfo.h"
#include "World/BFRoute.h"
#include "World/BFWall.h"

namespace BFNavShape
{
	/** The person the places are measured for: thinner than an operator, so that a door has two free columns across. */
	constexpr float Radius = 22.f;
	/** An operator is a little wider than that: the straight lines keep so far from the corners. */
	constexpr float Body = 33.f;
	constexpr float HalfHeight = 68.f;
	/** Places a search may look at before it gives up. */
	constexpr int32 MaxExpanded = 120000;
	constexpr int32 MaxSide = 900;
	/** Floors one above the other in a column, furniture included. */
	constexpr int32 MaxFloors = 8;
	/** Columns looked at together when the map is drawn. */
	constexpr int32 Batch = 512;
	/** Corners the map is measured from. */
	constexpr int32 Corners = 8;
	constexpr float Unreached = 1.0e9f;
}

UBFNavGrid* UBFNavGrid::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBFNavGrid>() : nullptr;
}

bool UBFNavGrid::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBFNavGrid::Reset()
{
	Columns.Empty();
	Cells.Empty();
	Visits.Empty();
	Corners.Empty();
	Front.Empty();
	bSurveyed = false;
	SizeX = SizeY = 0;
	Known = WarmPass = WarmNext = 0;
}

bool UBFNavGrid::Prepare()
{
	if (!Columns.IsEmpty())
	{
		return true;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// the map covers the places of the mission: the starts, the routes, the bombs, and some room around them
	FBox Box(ForceInit);
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		Box += It->GetActorLocation();
	}
	for (TActorIterator<ABFRoute> It(World); It; ++It)
	{
		for (const FVector& Point : It->Points)
		{
			Box += Point;
		}
	}
	for (TActorIterator<ABFBomb> It(World); It; ++It)
	{
		Box += It->GetActorLocation();
	}
	if (!Box.IsValid)
	{
		Box = FBox(FVector(-2000.f, -2000.f, 0.f), FVector(2000.f, 2000.f, 100.f));
	}
	Top = static_cast<float>(Box.Max.Z) + 1500.f; // over the roofs
	Bottom = static_cast<float>(Box.Min.Z) - 400.f;
	Box = Box.ExpandBy(FVector(500.f, 500.f, 0.f));
	Origin = FVector2D(Box.Min.X, Box.Min.Y);
	SizeX = FMath::Clamp(FMath::CeilToInt32(static_cast<float>(Box.GetSize().X) / CellSize), 1, BFNavShape::MaxSide);
	SizeY = FMath::Clamp(FMath::CeilToInt32(static_cast<float>(Box.GetSize().Y) / CellSize), 1, BFNavShape::MaxSide);
	Columns.SetNum(SizeX * SizeY);
	Cells.Reserve(Columns.Num());
	return true;
}

void UBFNavGrid::CollectIgnored()
{
	bIgnoredKnown = true;
	Ignored.Reset();
	// boards over a door count as free too: whoever comes to them takes them down
	for (TActorIterator<ABFWall> It(GetWorld()); It; ++It)
	{
		if (It->IsBarricade())
		{
			Ignored.Add(*It);
		}
	}
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		Ignored.Add(*It);
	}
	for (TActorIterator<ABFDoor> It(GetWorld()); It; ++It)
	{
		Ignored.Add(*It);
	}
	for (TActorIterator<ABFDefuser> It(GetWorld()); It; ++It)
	{
		Ignored.Add(*It);
	}
}

void UBFNavGrid::CollectLeaves()
{
	for (const int32 Column : LeafColumns)
	{
		if (LeafMarks.IsValidIndex(Column))
		{
			LeafMarks[Column] = 0;
		}
	}
	LeafColumns.Reset();
	Leaves.Reset();
	LeafMarks.SetNumZeroed(Columns.Num());
	for (TActorIterator<ABFDoor> It(GetWorld()); It; ++It)
	{
		if (!It->IsOpen())
		{
			continue;
		}
		const FTransform& Frame = It->GetActorTransform();
		const FVector End = Frame.TransformPosition(FRotator(0.f, It->GetOpenState() * It->OpenAngle, 0.f).Vector() * It->Width);
		const FLeaf Leaf = { FVector2D(Frame.GetLocation()), FVector2D(End), Frame.GetLocation().Z };
		Leaves.Add(Leaf);
		FBox2D Box(ForceInit);
		Box += Leaf.Hinge;
		Box += Leaf.End;
		Box = Box.ExpandBy(BFNavShape::Body + CellSize);
		for (double X = Box.Min.X; X <= Box.Max.X; X += CellSize)
		{
			for (double Y = Box.Min.Y; Y <= Box.Max.Y; Y += CellSize)
			{
				if (const int32 Column = ColumnOf(FVector(X, Y, 0.0)); Column != INDEX_NONE)
				{
					LeafMarks[Column] = 1;
					LeafColumns.Add(Column);
				}
			}
		}
	}
}

bool UBFNavGrid::IsLeafAt(int32 Cell) const
{
	if (!LeafMarks.IsValidIndex(Cells[Cell].Column) || !LeafMarks[Cells[Cell].Column])
	{
		return false;
	}
	const FVector2D Where = MiddleOf(Cells[Cell].Column);
	for (const FLeaf& Leaf : Leaves)
	{
		if (FMath::Abs(Leaf.Floor - Cells[Cell].Z) < 120.0 && FVector2D::DistSquared(Where, FMath::ClosestPointOnSegment2D(Where, Leaf.Hinge, Leaf.End)) < FMath::Square(BFNavShape::Body))
		{
			return true;
		}
	}
	return false;
}

int32 UBFNavGrid::ColumnOf(const FVector& Where) const
{
	const int32 X = FMath::FloorToInt32(static_cast<float>(Where.X - Origin.X) / CellSize);
	const int32 Y = FMath::FloorToInt32(static_cast<float>(Where.Y - Origin.Y) / CellSize);
	return X >= 0 && Y >= 0 && X < SizeX && Y < SizeY ? Y * SizeX + X : INDEX_NONE;
}

FVector2D UBFNavGrid::MiddleOf(int32 Column) const
{
	return FVector2D(Origin.X + (Column % SizeX + 0.5) * CellSize, Origin.Y + (Column / SizeX + 0.5) * CellSize);
}

FVector UBFNavGrid::PlaceOf(int32 Cell) const
{
	return FVector(MiddleOf(Cells[Cell].Column), Cells[Cell].Z);
}

const UBFNavGrid::FColumn& UBFNavGrid::Look(int32 Index)
{
	if (Columns[Index].bKnown)
	{
		return Columns[Index];
	}
	if (!bIgnoredKnown)
	{
		CollectIgnored(); // only when there is something to look at: a big map has thousands of actors
	}
	FProbe Seen;
	Probe(Index, Seen);
	return Keep(Index, Seen);
}

void UBFNavGrid::Probe(int32 Index, FProbe& Out) const
{
	static_assert(UE_ARRAY_COUNT(Out.Floors) == BFNavShape::MaxFloors);
	const FVector2D Middle = MiddleOf(Index);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFNavGrid), false);
	Params.AddIgnoredActors(Ignored);
	FCollisionQueryParams Going = Params;
	const UWorld* World = GetWorld();
	double From = Top;
	double Cover = UE_BIG_NUMBER; // the last surface met on the way down
	// from the sky down: each surface met is a floor when a body fits on it; then on below it
	for (int32 Step = 0; Step < 48 && Out.Count < BFNavShape::MaxFloors; ++Step)
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, FVector(Middle, From), FVector(Middle, Bottom), ECC_Pawn, Going))
		{
			break;
		}
		if (Hit.bStartPenetrating || !Hit.GetComponent())
		{
			// inside something solid: it is left out from here down
			if (!Hit.GetComponent())
			{
				break;
			}
			Going.AddIgnoredComponent(Hit.GetComponent());
			continue;
		}
		const double Z = Hit.ImpactPoint.Z;
		if (Hit.ImpactNormal.Z >= 0.7f)
		{
			// the layers of a slab (boards, joists, ceiling) are one floor: what lies less than a step under another surface is inside it
			const bool bBuried = Cover - Z <= MaxStep;
			Cover = Z;
			// room for a body above the height of a step
			const FVector Body(Middle, Z + MaxStep + BFNavShape::HalfHeight + 2.0);
			if (!bBuried && !World->OverlapBlockingTestByChannel(Body, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(BFNavShape::Radius, BFNavShape::HalfHeight), Params))
			{
				Out.Floors[Out.Count++] = static_cast<float>(Z);
			}
		}
		From = Z - 1.0;
	}
}

const UBFNavGrid::FColumn& UBFNavGrid::Keep(int32 Index, const FProbe& Seen)
{
	const int32 Count = Seen.Count;
	FColumn& Column = Columns[Index];
	Column.bKnown = true;
	++Known;
	if (Count > Column.Room)
	{
		Column.First = Cells.AddDefaulted(Count);
		Column.Room = static_cast<uint8>(Count);
	}
	Column.Count = static_cast<uint8>(Count);
	for (int32 Floor = 0; Floor < Count; ++Floor)
	{
		FCell& Cell = Cells[Column.First + Floor];
		Cell.Z = Seen.Floors[Floor];
		Cell.Column = Index;
		Cell.Crowd = -1;
	}
	return Column;
}

int32 UBFNavGrid::StepTo(float Z, int32 Index)
{
	const FColumn& Column = Look(Index);
	int32 Best = INDEX_NONE;
	float Least = MaxStep;
	for (int32 Cell = Column.First; Cell < Column.First + Column.Count; ++Cell)
	{
		const float Gap = FMath::Abs(Cells[Cell].Z - Z);
		if (Gap <= Least)
		{
			Least = Gap;
			Best = Cell;
		}
	}
	return Best;
}

int32 UBFNavGrid::PlaceAt(int32 Index, float Z, bool bLevel)
{
	// a point is given at the feet or at the chest: the lowest floor just under it (not the table beside), or else the
	// nearest one below
	const FColumn& Column = Look(Index);
	int32 Below = INDEX_NONE;
	for (int32 Cell = Column.First + Column.Count - 1; Column.Count > 0 && Cell >= Column.First; --Cell)
	{
		const float Gap = Z - Cells[Cell].Z;
		if (Gap < -45.f)
		{
			break;
		}
		if (Gap <= 150.f)
		{
			return Cell;
		}
		Below = Gap < 330.f && !bLevel ? Cell : Below;
	}
	return Below;
}

int32 UBFNavGrid::Crowding(int32 Cell)
{
	if (Cells[Cell].Crowd >= 0)
	{
		return Cells[Cell].Crowd;
	}
	const float Z = Cells[Cell].Z;
	const int32 X = Cells[Cell].Column % SizeX;
	const int32 Y = Cells[Cell].Column / SizeX;
	int8 Count = 0;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const int32 NX = X + DX;
			const int32 NY = Y + DY;
			if ((DX || DY) && (NX < 0 || NY < 0 || NX >= SizeX || NY >= SizeY || StepTo(Z, NY * SizeX + NX) == INDEX_NONE))
			{
				++Count;
			}
		}
	}
	Cells[Cell].Crowd = Count;
	return Count;
}

int32 UBFNavGrid::NearestFree(const FVector& Where, int32 Rings)
{
	// the floor of that storey before the one under it (a table in a bay: not the snow below), and a place one can walk to
	// before a hollow between the furniture
	for (const bool bReached : { true, false })
	{
		for (const bool bLevel : { true, false })
		{
			if (bReached && !bSurveyed)
			{
				continue;
			}
			if (const int32 Cell = NearestFree(Where, Rings, bLevel, bReached); Cell != INDEX_NONE)
			{
				return Cell;
			}
		}
	}
	return INDEX_NONE;
}

int32 UBFNavGrid::NearestFree(const FVector& Where, int32 Rings, bool bLevel, bool bReached)
{
	const int32 Column = ColumnOf(Where);
	if (Column == INDEX_NONE)
	{
		return INDEX_NONE;
	}
	const float Z = static_cast<float>(Where.Z);
	if (const int32 Here = PlaceAt(Column, Z, bLevel); Here != INDEX_NONE && (!bReached || IsReached(Here)))
	{
		return Here;
	}
	const int32 X = Column % SizeX;
	const int32 Y = Column / SizeX;
	for (int32 Ring = 1; Ring <= Rings; ++Ring)
	{
		int32 Best = INDEX_NONE;
		int32 BestDistance = MAX_int32;
		for (int32 DY = -Ring; DY <= Ring; ++DY)
		{
			for (int32 DX = -Ring; DX <= Ring; ++DX)
			{
				const int32 NX = X + DX;
				const int32 NY = Y + DY;
				if ((FMath::Abs(DX) != Ring && FMath::Abs(DY) != Ring) || NX < 0 || NY < 0 || NX >= SizeX || NY >= SizeY)
				{
					continue;
				}
				const int32 Distance = DX * DX + DY * DY;
				if (Distance >= BestDistance)
				{
					continue;
				}
				if (const int32 Cell = PlaceAt(NY * SizeX + NX, Z, bLevel); Cell != INDEX_NONE && (!bReached || IsReached(Cell)))
				{
					Best = Cell;
					BestDistance = Distance;
				}
			}
		}
		if (Best != INDEX_NONE)
		{
			return Best;
		}
	}
	return INDEX_NONE;
}

bool UBFNavGrid::IsLineFree(int32 From, int32 To)
{
	const FVector A = PlaceOf(From);
	const FVector B = PlaceOf(To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(static_cast<float>(FVector::Dist2D(A, B)) / (CellSize * 0.5f)));
	int32 Column = Cells[From].Column;
	float Z = Cells[From].Z;
	int32 Last = From;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const int32 Next = ColumnOf(FMath::Lerp(A, B, static_cast<double>(Step) / Steps));
		if (Next == INDEX_NONE)
		{
			return false;
		}
		if (Next != Column)
		{
			Last = StepTo(Z, Next);
			if (Last == INDEX_NONE || (IsLeafAt(Last) && !IsLeafAt(From)))
			{
				return false;
			}
			Column = Next;
			Z = Cells[Last].Z;
		}
	}
	return Last == To;
}

bool UBFNavGrid::IsRoomy(const FVector& From, const FVector& To)
{
	if (!bIgnoredKnown)
	{
		CollectIgnored();
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFNavBody), false);
	Params.AddIgnoredActors(Ignored);
	const FVector Up(0.0, 0.0, 108.0); // over a step, the seat of a chair is not one
	return !GetWorld()->SweepTestByChannel(From + Up, To + Up, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(BFNavShape::Body, 62.f), Params);
}

bool UBFNavGrid::IsFree(const FVector& Where)
{
	if (!Prepare())
	{
		return false;
	}
	bIgnoredKnown = false;
	const int32 Column = ColumnOf(Where);
	return Column != INDEX_NONE && PlaceAt(Column, static_cast<float>(Where.Z)) != INDEX_NONE;
}

bool UBFNavGrid::Warm(float Milliseconds)
{
	if (bSurveyed || !Prepare())
	{
		return true;
	}
	bIgnoredKnown = false;
	const double End = FPlatformTime::Seconds() + Milliseconds * 0.001;
	const ABFMapInfo* Map = ABFMapInfo::Current();
	const FBox2D House = Map ? Map->GetPlanBox() : FBox2D(ForceInit);
	TArray<int32> Batch;
	TArray<FProbe> Seen;
	Batch.Reserve(BFNavShape::Batch);
	for (; WarmPass < 2; ++WarmPass, WarmNext = 0)
	{
		if (WarmPass == 0 && !House.bIsValid)
		{
			continue;
		}
		while (WarmNext < Columns.Num())
		{
			// many at once on every processor; kept in their order, so the map comes out always the same
			Batch.Reset();
			for (; WarmNext < Columns.Num() && Batch.Num() < BFNavShape::Batch; ++WarmNext)
			{
				if (!Columns[WarmNext].bKnown && (WarmPass == 1 || House.IsInside(MiddleOf(WarmNext))))
				{
					Batch.Add(WarmNext);
				}
			}
			if (Batch.IsEmpty())
			{
				continue;
			}
			if (!bIgnoredKnown)
			{
				CollectIgnored();
			}
			Seen.Reset();
			Seen.SetNum(Batch.Num());
			ParallelFor(TEXT("BFNavGrid"), Batch.Num(), 16, [this, &Batch, &Seen](int32 Each) { Probe(Batch[Each], Seen[Each]); });
			for (int32 Each = 0; Each < Batch.Num(); ++Each)
			{
				Keep(Batch[Each], Seen[Each]);
			}
			if (FPlatformTime::Seconds() > End)
			{
				return false;
			}
		}
	}
	return Survey(End);
}

bool UBFNavGrid::Survey(double End)
{
	const auto Less = [](const FOpen& A, const FOpen& B) { return A.Score < B.Score; };
	const auto Begin = [this, &Less](int32 Cell)
	{
		Corners.AddDefaulted_GetRef().Init(BFNavShape::Unreached, Cells.Num());
		Corners.Last()[Cell] = 0.f;
		Front.Reset();
		Front.HeapPush({ Cell, 0.f }, Less);
	};
	if (Corners.IsEmpty())
	{
		// the first one: where the attackers arrive
		int32 First = INDEX_NONE;
		for (TActorIterator<APlayerStart> It(GetWorld()); It && First == INDEX_NONE; ++It)
		{
			First = It->PlayerStartTag == TEXT("Attack") ? NearestFree(It->GetActorLocation(), 8, false, false) : INDEX_NONE;
		}
		if (First == INDEX_NONE)
		{
			bSurveyed = false;
			WarmPass = 2;
			return true;
		}
		Begin(First);
	}
	int32 Turns = 0;
	while (true)
	{
		TArray<float>& Field = Corners.Last();
		while (Front.Num() > 0)
		{
			if ((++Turns & 255) == 0 && FPlatformTime::Seconds() > End)
			{
				return false;
			}
			FOpen Node;
			Front.HeapPop(Node, Less, EAllowShrinking::No);
			if (Node.Score > Field[Node.Cell])
			{
				continue;
			}
			const float Z = Cells[Node.Cell].Z;
			const int32 X = Cells[Node.Cell].Column % SizeX;
			const int32 Y = Cells[Node.Cell].Column / SizeX;
			int32 Around[3][3];
			for (int32 DY = -1; DY <= 1; ++DY)
			{
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					const int32 NX = X + DX;
					const int32 NY = Y + DY;
					Around[DY + 1][DX + 1] = (DX || DY) && NX >= 0 && NY >= 0 && NX < SizeX && NY < SizeY ? StepTo(Z, NY * SizeX + NX) : INDEX_NONE;
				}
			}
			for (int32 DY = -1; DY <= 1; ++DY)
			{
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					const int32 Next = Around[DY + 1][DX + 1];
					// across a corner only when both sides of it are free, as for a way
					if (Next == INDEX_NONE || (DX && DY && (Around[1][DX + 1] == INDEX_NONE || Around[DY + 1][1] == INDEX_NONE)))
					{
						continue;
					}
					if (!Field.IsValidIndex(Next))
					{
						Field.SetNumUninitialized(Cells.Num());
						for (int32 Index = Next; Index < Field.Num(); ++Index)
						{
							Field[Index] = BFNavShape::Unreached;
						}
					}
					const float Cost = Node.Score + (DX && DY ? 1.4142f : 1.f) * (1.f + 0.3f * static_cast<float>(Crowding(Next)));
					if (Cost < Field[Next])
					{
						Field[Next] = Cost;
						Front.HeapPush({ Next, Cost }, Less);
					}
				}
			}
		}
		if (Corners.Num() >= BFNavShape::Corners)
		{
			bSurveyed = true;
			Front.Empty();
			return true;
		}
		// the next one: the place farthest from all those so far
		int32 Far = INDEX_NONE;
		float Most = 0.f;
		for (int32 Cell = 0; Cell < Corners[0].Num(); ++Cell)
		{
			float Nearest = BFNavShape::Unreached;
			for (const TArray<float>& One : Corners)
			{
				Nearest = FMath::Min(Nearest, One.IsValidIndex(Cell) ? One[Cell] : 0.f);
			}
			if (Nearest < BFNavShape::Unreached && Nearest > Most)
			{
				Most = Nearest;
				Far = Cell;
			}
		}
		if (Far == INDEX_NONE)
		{
			bSurveyed = true;
			return true;
		}
		Begin(Far);
	}
}

bool UBFNavGrid::IsReached(int32 Cell) const
{
	// a place found after the survey (a wall blown open) counts as one that can be reached
	return !bSurveyed || !Corners[0].IsValidIndex(Cell) || Corners[0][Cell] < BFNavShape::Unreached;
}

float UBFNavGrid::FarFrom(int32 Cell, int32 Goal) const
{
	float Most = 0.f;
	for (const TArray<float>& Field : Corners)
	{
		if (Field.IsValidIndex(Cell) && Field.IsValidIndex(Goal) && Field[Cell] < BFNavShape::Unreached && Field[Goal] < BFNavShape::Unreached)
		{
			Most = FMath::Max(Most, FMath::Abs(Field[Goal] - Field[Cell]) - 3.f);
		}
	}
	return Most;
}

FString UBFNavGrid::Describe(const FVector& Where)
{
	if (!Prepare())
	{
		return TEXT("no map");
	}
	CollectIgnored();
	const int32 Index = ColumnOf(Where);
	if (Index == INDEX_NONE)
	{
		return FString::Printf(TEXT("outside the map (%.0f, %.0f, %d x %d columns)"), Origin.X, Origin.Y, SizeX, SizeY);
	}
	const FColumn Column = Look(Index);
	FString Text = FString::Printf(TEXT("column %d, floors:"), Index);
	for (int32 Cell = Column.First; Cell < Column.First + Column.Count; ++Cell)
	{
		Text += FString::Printf(TEXT(" %.0f%s"), Cells[Cell].Z, IsReached(Cell) ? TEXT("") : TEXT(" (cut off)"));
	}
	const int32 Here = PlaceAt(Index, static_cast<float>(Where.Z));
	Text += Here != INDEX_NONE ? FString::Printf(TEXT("; free here (%.1f)"), Cells[Here].Z) : FString(TEXT("; taken here"));
	if (const int32 Near = NearestFree(Where, 8); Near != INDEX_NONE)
	{
		Text += FString::Printf(TEXT("; the nearest place is %s%s"), *PlaceOf(Near).ToCompactString(), IsReached(Near) ? TEXT("") : TEXT(" (cut off)"));
	}
	const FVector2D Middle = MiddleOf(Index);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BFNavGrid), false);
	Params.AddIgnoredActors(Ignored);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(Middle, Where.Z + 10.0), FVector(Middle, Bottom), ECC_Pawn, Params))
	{
		Text += FString::Printf(TEXT("; under it %s (%s) at %.1f, normal %.2f"), *GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), Hit.ImpactPoint.Z, Hit.ImpactNormal.Z);
		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByChannel(Overlaps, FVector(Middle, Hit.ImpactPoint.Z + MaxStep + BFNavShape::HalfHeight + 2.0), FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(BFNavShape::Radius, BFNavShape::HalfHeight), Params);
		for (const FOverlapResult& Overlap : Overlaps)
		{
#if WITH_EDITOR
			const FString Name = Overlap.GetActor() ? Overlap.GetActor()->GetActorLabel() : FString();
#else
			const FString Name = GetNameSafe(Overlap.GetActor());
#endif
			Text += FString::Printf(TEXT("; in the way: %s.%s%s"), *Name, *GetNameSafe(Overlap.GetComponent()), Overlap.bBlockingHit ? TEXT(" (blocks)") : TEXT(""));
		}
	}
	return Text;
}

void UBFNavGrid::Invalidate(const FBox& Box)
{
	if (Columns.IsEmpty())
	{
		return;
	}
	const int32 X0 = FMath::FloorToInt32(static_cast<float>(Box.Min.X - Origin.X) / CellSize);
	const int32 X1 = FMath::FloorToInt32(static_cast<float>(Box.Max.X - Origin.X) / CellSize);
	const int32 Y0 = FMath::FloorToInt32(static_cast<float>(Box.Min.Y - Origin.Y) / CellSize);
	const int32 Y1 = FMath::FloorToInt32(static_cast<float>(Box.Max.Y - Origin.Y) / CellSize);
	for (int32 Y = FMath::Max(Y0 - 1, 0); Y <= FMath::Min(Y1 + 1, SizeY - 1); ++Y)
	{
		for (int32 X = FMath::Max(X0 - 1, 0); X <= FMath::Min(X1 + 1, SizeX - 1); ++X)
		{
			FColumn& Column = Columns[Y * SizeX + X];
			if (X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1)
			{
				Known -= Column.bKnown ? 1 : 0;
				Column.bKnown = false;
			}
			for (int32 Cell = Column.First; Cell < Column.First + Column.Count; ++Cell)
			{
				Cells[Cell].Crowd = -1;
			}
		}
	}
}

UBFNavGrid::FVisit& UBFNavGrid::Visit(int32 Cell)
{
	if (!Visits.IsValidIndex(Cell))
	{
		Visits.SetNum(FMath::Max(Cells.Num(), Cell + 1) + 4096); // looking around finds new places during a search
	}
	return Visits[Cell];
}

bool UBFNavGrid::FindPath(const FVector& From, const FVector& To, TArray<FVector>& OutPath)
{
	OutPath.Reset();
	if (!Prepare())
	{
		return false;
	}
	bIgnoredKnown = false;
	CollectLeaves();
	const int32 Start = NearestFree(From, 3);
	const int32 Goal = NearestFree(To, 8);
	if (Start == INDEX_NONE || Goal == INDEX_NONE)
	{
		return false;
	}

	++Search;
	TArray<FOpen> Open;
	const auto Less = [](const FOpen& A, const FOpen& B) { return A.Score < B.Score; };
	const int32 GoalX = Cells[Goal].Column % SizeX;
	const int32 GoalY = Cells[Goal].Column / SizeX;
	const auto Guess = [this, GoalX, GoalY, Goal](int32 Cell)
	{
		const int32 Column = Cells[Cell].Column;
		const int32 DX = FMath::Abs(Column % SizeX - GoalX);
		const int32 DY = FMath::Abs(Column / SizeX - GoalY);
		const float Straight = static_cast<float>(FMath::Max(DX, DY)) + 0.4142f * static_cast<float>(FMath::Min(DX, DY));
		return bSurveyed ? FMath::Max(Straight, FarFrom(Cell, Goal)) : Straight;
	};
	{
		FVisit& First = Visit(Start);
		First.Cost = 0.f;
		First.Parent = INDEX_NONE;
		First.Seen = Search;
	}
	Open.HeapPush({ Start, Guess(Start) }, Less);
	bool bFound = false;
	int32 Expanded = 0;
	while (Open.Num() > 0 && Expanded < BFNavShape::MaxExpanded)
	{
		FOpen Node;
		Open.HeapPop(Node, Less, EAllowShrinking::No);
		if (Visit(Node.Cell).Closed == Search)
		{
			continue;
		}
		Visit(Node.Cell).Closed = Search;
		++Expanded;
		if (Node.Cell == Goal)
		{
			bFound = true;
			break;
		}
		const float Z = Cells[Node.Cell].Z;
		const float Cost = Visit(Node.Cell).Cost;
		const int32 X = Cells[Node.Cell].Column % SizeX;
		const int32 Y = Cells[Node.Cell].Column / SizeX;
		// the eight columns around: the place in each one can step to
		int32 Around[3][3];
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const int32 NX = X + DX;
				const int32 NY = Y + DY;
				Around[DY + 1][DX + 1] = (DX || DY) && NX >= 0 && NY >= 0 && NX < SizeX && NY < SizeY ? StepTo(Z, NY * SizeX + NX) : INDEX_NONE;
			}
		}
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const int32 Next = Around[DY + 1][DX + 1];
				if (Next == INDEX_NONE || Visit(Next).Closed == Search)
				{
					continue;
				}
				// across a corner only when both sides of it are free
				if (DX && DY && (Around[1][DX + 1] == INDEX_NONE || Around[DY + 1][1] == INDEX_NONE))
				{
					continue;
				}
				const float NewCost = Cost + (DX && DY ? 1.4142f : 1.f) * (1.f + 0.3f * static_cast<float>(Crowding(Next)) + (IsLeafAt(Next) ? 14.f : 0.f));
				FVisit& There = Visit(Next);
				if (There.Seen != Search || NewCost < There.Cost)
				{
					There.Seen = Search;
					There.Cost = NewCost;
					There.Parent = Node.Cell;
					Open.HeapPush({ Next, NewCost + Guess(Next) }, Less);
				}
			}
		}
	}
	if (!bFound)
	{
		return false;
	}

	TArray<int32> Chain;
	for (int32 Cell = Goal; Cell != INDEX_NONE; Cell = Visits[Cell].Parent)
	{
		Chain.Add(Cell);
	}
	Algo::Reverse(Chain);
	// the corners are cut where the straight line between two places of the way is free
	int32 Anchor = 0;
	// the first line starts where the body is, not in the middle of its column
	FVector Here = PlaceOf(Start);
	if (FVector::Dist2D(From, Here) < 30.0)
	{
		Here = FVector(From.X, From.Y, Here.Z);
	}
	else
	{
		OutPath.Add(Here);
	}
	while (Anchor < Chain.Num() - 1)
	{
		int32 Far = Anchor + 1;
		for (int32 Try = Anchor + 2; Try < Chain.Num(); ++Try)
		{
			if (IsLineFree(Chain[Anchor], Chain[Try]))
			{
				Far = Try;
			}
			else if (Try - Far > 6)
			{
				break;
			}
		}
		while (Far > Anchor + 1 && !IsRoomy(Here, PlaceOf(Chain[Far])))
		{
			Far = Anchor + (Far - Anchor) / 2;
		}
		Here = PlaceOf(Chain[Far]);
		OutPath.Add(Here);
		Anchor = Far;
	}
	// the very place asked for when a person fits there
	if (ColumnOf(To) == Cells[Goal].Column)
	{
		const FVector Last(To.X, To.Y, Cells[Goal].Z);
		if (OutPath.IsEmpty())
		{
			OutPath.Add(Last);
		}
		else
		{
			OutPath.Last() = Last;
		}
	}
	else if (OutPath.IsEmpty())
	{
		OutPath.Add(PlaceOf(Goal));
	}
	return true;
}
