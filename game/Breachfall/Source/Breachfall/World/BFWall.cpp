#include "World/BFWall.h"
#include "Breachfall.h"

#include "AI/BFNavGrid.h"
#include "Audio/BFSoundLibrary.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gadgets/BFGadgetLibrary.h"
#include "Game/BFGameMode.h"
#include "Game/BFMatchState.h"
#include "Net/UnrealNetwork.h"
#include "Player/BFCharacter.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/BFImpactEffect.h"
#include "AI/BFBotController.h"
#include "World/BFDoor.h"
#include "World/BFWallShape.h"

#define LOCTEXT_NAMESPACE "BFWall"

using namespace UE::Geometry;

ABFWall::ABFWall()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	// the holes of every wall must be right for every player, wherever they stand
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Skins = CreateDefaultSubobject<UDynamicMeshComponent>(TEXT("Skins"));
	Skins->SetupAttachment(Root);
	Skins->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	// the fields, not SetComplexAsSimpleCollisionEnabled(): that one makes the collision data already on the
	// class default object, and a packaged game cannot find it again when it loads the walls of a map
	Skins->bEnableComplexCollision = true;
	Skins->CollisionType = ECollisionTraceFlag::CTF_UseComplexAsSimple;
	Skins->SetTangentsType(EDynamicMeshComponentTangentsMode::AutoCalculated);

	// the engine's cube as Nanite: drawn all together, shadows included, instead of wall by wall for every lamp
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Game/Meshes/SM_BF_Blocco.SM_BF_Blocco"));
	auto MakeParts = [this](const TCHAR* Name)
	{
		UInstancedStaticMeshComponent* Parts = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Parts->SetupAttachment(Root);
		Parts->SetMobility(EComponentMobility::Movable);
		Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Parts->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		if (Cube.Succeeded())
		{
			Parts->SetStaticMesh(Cube.Object);
		}
		return Parts;
	};
	Studs = MakeParts(TEXT("Studs"));
	Bars = MakeParts(TEXT("Bars"));
	Ribs = MakeParts(TEXT("Ribs"));
	Props = MakeParts(TEXT("Props"));
	Proxy = MakeParts(TEXT("Proxy"));
	Rising = MakeParts(TEXT("Rising"));
	Trims = MakeParts(TEXT("Trims"));
	TrimsBack = MakeParts(TEXT("TrimsBack"));
	// lying on the wall, which the proxy already stands for; the steel on its way up would have the light's map drawn again
	// at every frame
	for (UInstancedStaticMeshComponent* Parts : { Bars.Get(), Ribs.Get(), Props.Get(), Rising.Get() })
	{
		Parts->bAffectDistanceFieldLighting = false;
	}
	// there for the indirect light: rooms do not light each other through a whole wall. Seen by the lamps only while the
	// wall is whole (Rebuild)
	Proxy->SetVisibility(false);
	Proxy->bAffectDynamicIndirectLighting = true;
	Proxy->bAffectIndirectLightingWhileHidden = true;
	Proxy->SetCastShadow(false);
}

void ABFWall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABFWall, Holes);
	DOREPLIFETIME(ABFWall, bReinforced);
	DOREPLIFETIME(ABFWall, SteelSide);
	DOREPLIFETIME(ABFWall, bGone);
	DOREPLIFETIME(ABFWall, GoneWay);
	DOREPLIFETIME(ABFWall, Rise);
}

void ABFWall::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Dress();
	LargeBuilt = -1;
	bFrameBuilt = false;
	FrameHoles = -1;
	TrimsBuilt = -1;
	IronsBuilt = -1;
	Rebuild();
}

void ABFWall::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	const UWorld* World = GetWorld();
	if (World && World->IsGameWorld() && HasAuthority() && IsBarricade())
	{
		bGone = true; // the round puts up those that begin up
	}
}

void ABFWall::BeginPlay()
{
	Super::BeginPlay();
	Dress();
	LargeBuilt = -1;
	bFrameBuilt = false;
	FrameHoles = -1;
	IronsBuilt = -1;
	Shown = Holes.Num();
	bSteelShown = bReinforced;
	bGoneShown = bGone;
	Rebuild();
}

void ABFWall::Dress()
{
	// it changes only when it is hit: not prepared again at every frame. Not in the constructor: this waits for the graphics
	// thread, and a packaged game builds the walls of a map on its loading thread, where that is not allowed
	if (Skins->GetMeshDrawPath() != EDynamicMeshDrawPath::StaticDraw)
	{
		Skins->SetMeshDrawPath(EDynamicMeshDrawPath::StaticDraw);
	}
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	const bool bOwnWood = Library && Library->BoardWood && (IsBarricade() || Kind == EBFPanel::Hatch);
	UMaterialInterface* Steel = Library && Library->SteelPaint ? Library->SteelPaint.Get() : SteelMaterial.Get();
	if (bOwnWood)
	{
		UMaterialInterface* First = Kind == EBFPanel::Hatch && Library->HatchWood ? Library->HatchWood.Get() : Library->BoardWood.Get();
		Skins->ConfigureMaterialSet({ First, Library->BoardDark ? Library->BoardDark.Get() : First, Library->BoardBroken ? Library->BoardBroken.Get() : First, Steel });
	}
	else
	{
		Skins->ConfigureMaterialSet({ PaintFront.Get(), PaintBack.Get(), CoreMaterial.Get(), Steel });
	}
	Studs->SetMaterial(0, StudMaterial);
	Proxy->SetMaterial(0, PaintFront);
	if (TrimMesh)
	{
		Trims->SetStaticMesh(TrimMesh);
		TrimsBack->SetStaticMesh(TrimMesh);
	}
	Trims->SetMaterial(0, TrimMaterial ? TrimMaterial : FrameMaterial);
	TrimsBack->SetMaterial(0, TrimBackMaterial ? TrimBackMaterial.Get() : Trims->GetMaterial(0));
	if (Kind == EBFPanel::Floor)
	{
		Studs->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName); // joists: they stop people and bullets
	}
	auto Use = [](UInstancedStaticMeshComponent* Parts, UStaticMesh* Model, UMaterialInterface* Fallback)
	{
		if (Model)
		{
			Parts->SetStaticMesh(Model);
			Parts->EmptyOverrideMaterials();
		}
		else if (Fallback)
		{
			Parts->SetMaterial(0, Fallback);
		}
	};
	// the plates stand in Ribs once they are up, in Rising while they go up
	UStaticMesh* Plate = !Library ? nullptr : Kind == EBFPanel::Hatch ? Library->SteelLeaf.Get() : Library->SteelPlate.Get();
	Use(Bars, Library ? Library->SteelBar.Get() : nullptr, FrameMaterial);
	Use(Ribs, Plate, Steel);
	Use(Props, Library ? Library->SteelProp.Get() : nullptr, FrameMaterial);
	Use(Rising, !IsBarricade() ? Plate : Library ? Library->Board.Get() : nullptr, IsBarricade() ? PaintFront.Get() : Steel);
	if (Library && IsBarricade())
	{
		Use(Trims, Library->BoardNails, nullptr);
		Use(TrimsBack, Library->BoardIron, nullptr);
		Trims->SetCastShadow(false);
		Trims->SetCullDistances(1800, 2400);
	}
	else if (Library && Kind == EBFPanel::Hatch)
	{
		Use(Trims, Library->HatchAbove, nullptr);
		Use(TrimsBack, Library->HatchBelow, nullptr);
	}
}

void ABFWall::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDirty)
	{
		Rebuild();
	}
	ShowNewHoles();
	BuildRise();
	SetActorTickEnabled(Rise.bOn);
}

void ABFWall::MarkDirty()
{
	bDirty = true;
	SetActorTickEnabled(true);
}

void ABFWall::BuildNow()
{
	if (bDirty)
	{
		Rebuild();
	}
}

void ABFWall::Reset()
{
	Super::Reset();
	ClearPieces();
	if (HasAuthority())
	{
		Holes.Reset();
		bReinforced = false;
		bGone = IsBarricade();
		bGoneShown = bGone;
		Rise = FBFSteelRise();
		Strength = 100.f;
		SteelSide = 1;
		bSteelShown = false;
		Shown = 0;
		MarkDirty();
		ForceNetUpdate();
	}
}

void ABFWall::OnRep_Holes()
{
	MarkDirty();
}

void ABFWall::OnRep_Steel()
{
	MarkDirty();
	if (bReinforced && !bSteelShown)
	{
		PlaySteel();
	}
	bSteelShown = bReinforced;
}

// ---- the shape ----

void ABFWall::Rebuild()
{
	bDirty = false;
	const double HalfWidth = Width * 0.5;
	const double Half = Thickness * 0.5;
	Skins->SetCollisionEnabled(bGone ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	if (bGone)
	{
		LayerArea[0] = LayerArea[1] = LayerArea[2] = 0.f;
		Skins->SetMesh(FDynamicMesh3());
		BuildStuds();
		BuildFrame();
		BuildTrims();
		BuildIrons();
		UpdateHung();
		return;
	}
	if (Holes.IsEmpty())
	{
		ClearPieces(); // whole again: the wood on the floor is the one that has been put back
	}

	TArray<FGeneralPolygon2d> Cuts[3];
	const bool bBoards = IsBarricade() || Kind == EBFPanel::Hatch;
	for (const FBFWallHole& Hole : Holes)
	{
		if (Kind == EBFPanel::Floor && Hole.Layer != SteelPlate && Hole.Radius >= 8.f)
		{
			// the boards of a floor snap one by one: the same hole, seen board after board
			BFWallShape::FBoard Virtual;
			Virtual.Grain = FVector2d(0.0, 1.0);
			Virtual.Long = Height;
			Virtual.Wide = BFWallShape::FloorBoard * 0.5;
			const int32 First = FMath::FloorToInt32((Hole.Centre.X - Hole.Radius) / BFWallShape::FloorBoard);
			const int32 Last = FMath::FloorToInt32((Hole.Centre.X + Hole.Radius) / BFWallShape::FloorBoard);
			for (int32 Index = First; Index <= Last; ++Index)
			{
				Virtual.Middle = FVector2d(BFWallShape::FloorBoard * (Index + 0.5), Height * 0.5);
				FPolygon2d Snapped;
				if (BFWallShape::Snap(Hole, Virtual, Index, Snapped, 0.05))
				{
					for (int32 Skin = 0; Skin < 2; ++Skin)
					{
						if (Hole.Layer == BothSkins || Hole.Layer == Skin)
						{
							Cuts[Skin].Add(FGeneralPolygon2d(Snapped));
						}
					}
				}
			}
			continue;
		}
		const FGeneralPolygon2d Shape(BFWallShape::Outline(Hole));
		if (Hole.Layer == FrontSkin || Hole.Layer == BothSkins)
		{
			Cuts[0].Add(Shape);
		}
		if (Hole.Layer == BackSkin || Hole.Layer == BothSkins)
		{
			Cuts[1].Add(Shape);
		}
		if (Hole.Layer == SteelPlate)
		{
			Cuts[2].Add(Shape);
		}
	}

	FDynamicMesh3 Mesh;
	BFWallShape::FWriter Out(Mesh, bBoards);
	const FPolygon2d Board = BFWallShape::Rectangle(0.0, 0.0, Width, Height);
	// slots: 0 the paint of the front, 1 of the back, 2 the gypsum, 3 the steel
	BFWallShape::FLayer Front;
	Front.OuterX = Half;
	Front.InnerX = Half - SkinThickness;
	Front.OuterMaterial = 0;
	Front.InnerMaterial = 2;
	Front.EdgeMaterial = 2;
	BFWallShape::FLayer Back = Front;
	Back.OuterX = -Half;
	Back.InnerX = -Half + SkinThickness;
	Back.OuterMaterial = 1;
	if (bBoards)
	{
		// board by board: what a blow takes from one is not taken from the next, and what nothing holds any more falls
		LayerArea[0] = LayerArea[1] = 0.f;
		const TArray<BFWallShape::FBoard> Boards = GetBoards();
		TArray<FAxisAlignedBox2d> Supports[2];
		if (IsBarricade())
		{
			for (const BFWallShape::FBoard& One : Boards)
			{
				if (One.bBatten)
				{
					constexpr int32 Parts = 8; // the one aslant in small boxes
					for (int32 k = 0; k < Parts; ++k)
					{
						const FVector2d A = One.At(One.Long * (2.0 * (k + 0.5) / Parts - 1.0), 0.0);
						Supports[0].Add(FAxisAlignedBox2d(A - FVector2d(3.5, FMath::Max(3.5, One.Skin == BackSkin ? One.Long / Parts : 3.5)), A + FVector2d(3.5, FMath::Max(3.5, One.Skin == BackSkin ? One.Long / Parts : 3.5))));
					}
				}
			}
		}
		else
		{
			for (const double Share : { 17.0 / 110.0, 93.0 / 110.0 })
			{
				Supports[0].Add(FAxisAlignedBox2d(FVector2d(0.0, Height * Share - 5.0), FVector2d(Width, Height * Share + 5.0)));
			}
		}
		for (int32 Index = 0; Index < Boards.Num(); ++Index)
		{
			const BFWallShape::FBoard& One = Boards[Index];
			TArray<const FBFWallHole*> Mine;
			bool bSnapped = false;
			for (const FBFWallHole& Hole : Holes)
			{
				double Along = 0.0;
				double Reach = 0.0;
				if (Hole.Layer == BothSkins || Hole.Layer == One.Skin)
				{
					Mine.Add(&Hole);
					bSnapped |= Hole.Radius >= 6.f && BFWallShape::SnapReach(Hole, One, Along, Reach);
				}
			}
			const TArray<FAxisAlignedBox2d> None;
			const TArray<FAxisAlignedBox2d>& Held = One.bBatten || (Kind == EBFPanel::Hatch && One.Skin == BackSkin) ? None : Supports[0];
			// where it has snapped one sees that it is made of sheets: three are drawn, each with its own break
			const int32 Sheets = bSnapped ? 3 : 1;
			constexpr double Edge[4] = { 0.0, 0.20, 0.74, 1.0 };
			double Left = 0.0;
			for (int32 Sheet = 0; Sheet < Sheets; ++Sheet)
			{
				BFWallShape::FBoard Ply = One;
				if (bSnapped)
				{
					Ply.Sheet = Sheet;
					Ply.bInner = Sheet < 2;
					Ply.FrontX = FMath::Lerp(One.FrontX, One.BackX, Edge[Sheet]);
					Ply.BackX = FMath::Lerp(One.FrontX, One.BackX, Edge[Sheet + 1]);
					Ply.Under = FMath::Abs(One.FrontX - One.BackX) * Edge[Sheet];
				}
				TArray<FGeneralPolygon2d> Taken;
				for (const FBFWallHole* Hole : Mine)
				{
					FPolygon2d Snapped;
					if (Hole->Radius >= 6.f && BFWallShape::Snap(*Hole, Ply, Index, Snapped))
					{
						Taken.Add(FGeneralPolygon2d(Snapped));
					}
					else
					{
						Taken.Add(FGeneralPolygon2d(BFWallShape::Torn(*Hole, Ply)));
					}
				}
				Left += BFWallShape::WriteBoard(Out, Ply, Taken, Held, HalfWidth, 2);
			}
			LayerArea[One.Skin] += static_cast<float>(Left / Sheets);
			for (const FBFWallHole* Hole : Mine)
			{
				if (bSnapped && Hole->Radius >= 6.f)
				{
					BFWallShape::WriteSplinters(Out, One, *Hole, Index, Holes, HalfWidth, 2);
				}
			}
		}
	}
	else
	{
		LayerArea[0] = static_cast<float>(BFWallShape::WriteLayer(Out, Board, Cuts[0], Front, HalfWidth));
		LayerArea[1] = static_cast<float>(BFWallShape::WriteLayer(Out, Board, Cuts[1], Back, HalfWidth));
	}
	LayerArea[2] = 0.f;
	if (bReinforced)
	{
		// three plates that have slid one out of the other: the edges stand out where they overlap
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const double Out3 = Half + BFWallShape::SteelGap + (Index == 1 ? 0.7 : 0.0);
			BFWallShape::FLayer Steel;
			Steel.InnerX = SteelSide * Out3;
			Steel.OuterX = SteelSide * (Out3 + BFWallShape::SteelThickness);
			Steel.OuterMaterial = Steel.InnerMaterial = Steel.EdgeMaterial = 3;
			const double Low = Index == 0 ? 2.0 : Height * BFWallShape::PlateEdge[Index] - (Index == 1 ? 3.0 : 0.0);
			const double High = Index == 2 ? Height - 3.0 : Height * BFWallShape::PlateEdge[Index + 1] + (Index == 1 ? 3.0 : 0.0);
			LayerArea[2] += static_cast<float>(BFWallShape::WriteLayer(Out, BFWallShape::Rectangle(1.5, Low, Width - 1.5, High), Cuts[2], Steel, HalfWidth));
		}
	}
	Skins->SetMesh(MoveTemp(Mesh));
	// a wall nobody has touched throws the shadow of a plain block, which hides inside it: the skins are drawn again for
	// every lamp around, the block is not
	const bool bWhole = Holes.IsEmpty() && !bBoards;
	Skins->SetCastShadow(!bWhole);
	Studs->SetCastShadow(!bWhole);
	Proxy->SetCastShadow(bWhole);
	Proxy->SetVisibility(bWhole);

	BuildStuds();
	BuildFrame();
	BuildTrims();
	BuildIrons();
	UpdateHung();
}

TArray<BFWallShape::FBoard> ABFWall::GetBoards() const
{
	const FVector Where = GetActorLocation();
	const int32 Seed = FMath::RoundToInt32(Where.X * 0.1) * 73 + FMath::RoundToInt32(Where.Y * 0.1) * 179 + FMath::RoundToInt32(Where.Z * 0.1) * 283 + 11;
	return IsBarricade() ? BFWallShape::BarricadeBoards(Width, Height, Thickness * 0.5, SkinThickness, bWindow, Seed)
		: BFWallShape::HatchBoards(Width, Height, Thickness * 0.5, SkinThickness, Seed);
}

void ABFWall::BuildIrons()
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (!Library || !Library->Board || (!IsBarricade() && Kind != EBFPanel::Hatch))
	{
		return;
	}
	TArray<const FBFWallHole*> Large;
	int32 Signature = 5;
	for (const FBFWallHole& Hole : Holes)
	{
		if (Hole.Radius >= 6.f && Hole.Layer != SteelPlate)
		{
			Large.Add(&Hole);
			Signature = Signature * 31 + Hole.Seed + 1;
		}
	}
	Signature = FMath::Abs(Signature * 8 + (bGone ? 4 : 0) + (bReinforced ? (SteelSide > 0 ? 1 : 2) : 0));
	if (Signature == IronsBuilt)
	{
		return;
	}
	IronsBuilt = Signature;
	Trims->ClearInstances();
	TrimsBack->ClearInstances();
	if (bGone)
	{
		return;
	}
	const float HalfWidth = Width * 0.5f;
	if (Kind == EBFPanel::Hatch)
	{
		const FVector Scale(1.0, Width / 110.0, Height / 110.0);
		if (!bReinforced || SteelSide < 0)
		{
			Trims->AddInstance(FTransform(FRotator::ZeroRotator, FVector(Thickness * 0.5f, 0.f, 0.f), Scale));
		}
		if (!bReinforced || SteelSide > 0)
		{
			TrimsBack->AddInstance(FTransform(FRotator(0.f, 180.f, 0.f), FVector(-Thickness * 0.5f, 0.f, 0.f), Scale));
		}
		return;
	}
	const auto Taken = [&Large](const FVector2d& P)
	{
		return Large.ContainsByPredicate([&P](const FBFWallHole* Hole) { return (FVector2d(Hole->Centre) - P).Length() < Hole->Radius * 1.15; });
	};
	const TArray<BFWallShape::FBoard> Boards = GetBoards();
	const BFWallShape::FBoard& Last = Boards.Last();
	const bool bBrace = Last.bBatten && Last.Skin == FrontSkin;
	for (const BFWallShape::FBoard& One : Boards)
	{
		if (One.Skin == BackSkin)
		{
			// three angle irons hold each batten to the frame
			const double Way = One.Middle.X < HalfWidth ? 1.0 : -1.0;
			for (const double Share : { -0.82, 0.05, 0.86 })
			{
				const FVector2d P = One.At(One.Long * Share, 0.0);
				TrimsBack->AddInstance(FTransform(FRotator(0.f, 0.f, 0.f), FVector(One.FrontX, P.X - Way * 1.0 - HalfWidth, P.Y), FVector(-1.0, Way, 1.0)));
			}
			continue;
		}
		if (One.bBatten)
		{
			continue;
		}
		const double Tall = FMath::Clamp(One.Wide / 8.4, 0.5, 1.2);
		for (const double U : { 4.6, static_cast<double>(Width) - 4.6 })
		{
			const FVector2d P = One.At((U - One.Middle.X) / One.Grain.X, 0.0);
			if (!Taken(P))
			{
				Trims->AddInstance(FTransform(FRotator(0.f, 0.f, 0.f), FVector(One.FrontX, P.X - HalfWidth, P.Y), FVector(1.0, 1.0, Tall)));
			}
		}
		if (bBrace)
		{
			// and two through the board nailed over them, where it crosses each
			const double T = FMath::Abs(Last.Grain.Y) > 0.05 ? (One.Middle.Y - Last.Middle.Y) / Last.Grain.Y : 0.0;
			const FVector2d P = Last.At(T, 0.0);
			if (FMath::Abs(T) < Last.Long - 3.0 && !Taken(P))
			{
				Trims->AddInstance(FTransform(FRotator(0.f, 0.f, 0.f), FVector(Last.FrontX, P.X - HalfWidth, P.Y), FVector(1.0, 1.6, Tall * 0.55)));
			}
		}
	}
}

void ABFWall::UpdateHung()
{
	if (IsBarricade() || IsFlat() || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	const auto Opens = [](const FBFWallHole& Hole) { return Hole.Layer != SteelPlate && Hole.Radius >= 6.f; };
	if (!bHungFound)
	{
		if (!bReinforced && !bGone && !Holes.ContainsByPredicate(Opens))
		{
			return; // looked for only when it matters: the walls are many, and most stay as they are
		}
		bHungFound = true;
		static const FName Tag(TEXT("BFHung"));
		const FTransform Here = GetActorTransform();
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (!It->ActorHasTag(Tag) || FVector::DistSquared(It->GetActorLocation(), Here.GetLocation()) > FMath::Square(500.0))
			{
				continue;
			}
			const FBox Box = It->GetComponentsBoundingBox(true).InverseTransformBy(Here);
			const FVector Middle = Box.GetCenter();
			const double Off = FMath::Abs(Middle.X) - Box.GetExtent().X - Thickness * 0.5;
			if (Off < 6.0 && Off > -8.0 && FMath::Abs(Middle.Y) - Box.GetExtent().Y < Width * 0.5 - 3.0 && Middle.Z > 0.0 && Middle.Z < Height)
			{
				FHung& One = Hung.AddDefaulted_GetRef();
				One.Actor = *It;
				One.Place = FBox2D(FVector2D(Box.Min.Y + Width * 0.5, Box.Min.Z), FVector2D(Box.Max.Y + Width * 0.5, Box.Max.Z));
				One.Side = Middle.X > 0.0 ? 1 : -1;
			}
		}
		UE_LOG(LogBreachfall, Verbose, TEXT("%s: %d things hang on it"), *GetName(), Hung.Num());
	}
	for (FHung& One : Hung)
	{
		bool bAway = bGone || (bReinforced && (SteelSide > 0) == (One.Side > 0));
		for (const FBFWallHole& Hole : Holes)
		{
			bAway |= Opens(Hole) && (Hole.Layer == BothSkins || (Hole.Layer == FrontSkin) == (One.Side > 0))
				&& One.Place.ComputeSquaredDistanceToPoint(FVector2D(Hole.Centre)) < FMath::Square(Hole.Radius * 0.6);
		}
		if (bAway != One.bAway && One.Actor.IsValid())
		{
			One.bAway = bAway;
			One.Actor->SetActorHiddenInGame(bAway);
			One.Actor->SetActorEnableCollision(!bAway);
		}
	}
}

void ABFWall::Scatter(const TArray<FTransform>& Pieces, const FVector& Push)
{
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	const UWorld* World = GetWorld();
	if (!Library || Library->BoardPieces.IsEmpty() || !World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	constexpr int32 Most = 16;
	for (const FTransform& Where : Pieces)
	{
		if (Flown.Num() >= Most)
		{
			if (Flown[0])
			{
				Flown[0]->DestroyComponent();
			}
			Flown.RemoveAt(0);
		}
		UStaticMesh* Model = Library->BoardPieces[FMath::RandHelper(Library->BoardPieces.Num())];
		if (!Model)
		{
			continue;
		}
		UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
		Piece->SetStaticMesh(Model);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCanEverAffectNavigation(false);
		Piece->bAffectDistanceFieldLighting = false;
		Piece->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
		// it lies on the floor and leans on walls; nobody trips over it, no bullet and no eye stops at it
		Piece->SetCollisionResponseToAllChannels(ECR_Ignore);
		Piece->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Piece->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Piece->IgnoreActorWhenMoving(this, true);
		Piece->SetWorldTransform(Where);
		Piece->RegisterComponent();
		Piece->SetSimulatePhysics(true);
		Piece->SetMassOverrideInKg(NAME_None, 1.2f, true);
		Piece->SetAngularDamping(0.8f);
		Piece->AddImpulse(Push * FMath::FRandRange(0.5f, 1.15f) + FMath::VRand() * 70.f + FVector(0.f, 0.f, FMath::FRandRange(-20.f, 70.f)), NAME_None, true);
		Piece->AddAngularImpulseInDegrees(FMath::VRand() * FMath::FRandRange(120.f, 520.f), NAME_None, true);
		Flown.Add(Piece);
	}
	World->GetTimerManager().SetTimer(SettleTimer, this, &ABFWall::SettlePieces, 7.f, false);
}

void ABFWall::SettlePieces()
{
	for (UStaticMeshComponent* Piece : Flown)
	{
		if (Piece)
		{
			Piece->SetSimulatePhysics(false);
			Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	GetWorldTimerManager().SetTimer(SettleTimer, this, &ABFWall::ClearPieces, 75.f, false);
}

void ABFWall::ClearPieces()
{
	for (UStaticMeshComponent* Piece : Flown)
	{
		if (Piece)
		{
			Piece->DestroyComponent();
		}
	}
	Flown.Reset();
}

void ABFWall::PlacePlate(UInstancedStaticMeshComponent* Into, float Out, float Foot, float Tall, float Lean, bool bTurned, float Side) const
{
	const UStaticMesh* Mesh = Into ? Into->GetStaticMesh() : nullptr;
	if (!Mesh)
	{
		return;
	}
	const FBox Bounds = Mesh->GetBoundingBox();
	const FVector Scale(1.0, (Width - 2.0) / FMath::Max(1.0, Bounds.GetSize().Y), Tall / FMath::Max(1.0, Bounds.Max.Z));
	const FQuat Turn = FQuat(FVector::ZAxisVector, Side > 0.f ? 0.0 : UE_DOUBLE_PI) * FQuat(FVector::XAxisVector, bTurned ? UE_DOUBLE_PI : 0.0)
		* FQuat(FVector::YAxisVector, FMath::DegreesToRadians(static_cast<double>(Lean)));
	Into->AddInstance(FTransform(Turn, FVector(Side * (Thickness * 0.5f + Out), 0.f, Foot), Scale));
}

void ABFWall::BuildStuds()
{
	TArray<const FBFWallHole*> Large;
	int32 Signature = 0;
	for (const FBFWallHole& Hole : Holes)
	{
		if (Hole.Layer == BothSkins && Hole.Radius >= LargeHole)
		{
			Large.Add(&Hole);
			Signature = Signature * 31 + Hole.Seed + 1;
		}
	}
	Signature = (Signature * 7 + Large.Num()) * 2 + (bGone ? 1 : 0);
	Signature = FMath::Abs(Signature);
	if (Signature == LargeBuilt)
	{
		return;
	}
	LargeBuilt = Signature;
	// an opening (or a wall made whole again) changes where the bots can walk
	if (UBFNavGrid* Grid = UBFNavGrid::Get(this))
	{
		// measured from the panel and not from what is left of it, which can be nothing
		const FBox Panel(FVector(-0.5 * Thickness, -0.5 * Width, 0.0), FVector(0.5 * Thickness, 0.5 * Width, Height));
		Grid->Invalidate(Panel.TransformBy(GetActorTransform()).ExpandBy(FVector(60.f, 60.f, 0.f)));
	}

	// wooden studs from plate to plate, every StudSpacing and at both ends; charges break them
	Studs->ClearInstances();
	if (bGone || IsBarricade() || Kind == EBFPanel::Hatch)
	{
		BuildProxy();
		return;
	}
	if (Kind == EBFPanel::Floor)
	{
		Large.Reset(); // no charge breaks the joists
	}
	const float Cavity = FMath::Max(1.f, Thickness - 2.f * SkinThickness - 0.3f);
	const float Stud = BFWallShape::StudWidth;
	TArray<float> Columns = { Stud * 0.5f };
	for (float U = StudSpacing; U < Width - StudSpacing * 0.5f; U += StudSpacing)
	{
		Columns.Add(U);
	}
	Columns.Add(Width - Stud * 0.5f);
	for (const float U : Columns)
	{
		for (const FVector2f& Piece : BFWallShape::Spans(Stud, Height - Stud, U, false, Large, 0.8f))
		{
			if (Piece.Y - Piece.X > 1.5f)
			{
				Studs->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, U - Width * 0.5f, (Piece.X + Piece.Y) * 0.5f),
					FVector(Cavity, Stud, Piece.Y - Piece.X) / 100.f));
			}
		}
	}
	Studs->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, Stud * 0.5f), FVector(Cavity, Width, Stud) / 100.f));
	Studs->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, Height - Stud * 0.5f), FVector(Cavity, Width, Stud) / 100.f));

	BuildProxy();
}

void ABFWall::BuildTrims()
{
	if (TrimFront.IsNearlyZero() && TrimBack.IsNearlyZero())
	{
		return;
	}
	TArray<const FBFWallHole*> Cut[2];
	int32 Signature = 17;
	for (const FBFWallHole& Hole : Holes)
	{
		if (Hole.Radius < 6.f)
		{
			continue; // a bullet does not take a board away
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			if (Hole.Layer == BothSkins || Hole.Layer == (Side == 0 ? FrontSkin : BackSkin))
			{
				Cut[Side].Add(&Hole);
				Signature = Signature * 31 + Hole.Seed * 2 + Side;
			}
		}
	}
	Signature = FMath::Abs(Signature * 8 + (bGone ? 4 : 0) + (bReinforced ? (SteelSide > 0 ? 1 : 2) : 0));
	if (Signature == TrimsBuilt)
	{
		return;
	}
	TrimsBuilt = Signature;
	Trims->ClearInstances();
	TrimsBack->ClearInstances();
	if (bGone || !Trims->GetStaticMesh())
	{
		return;
	}
	const FVector Bounds = Trims->GetStaticMesh()->GetBoundingBox().GetSize().ComponentMax(FVector(0.01));
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Out = Side == 0 ? 1.f : -1.f;
		if (bReinforced && (SteelSide > 0) == (Side == 0))
		{
			continue; // unscrewed to let the plate lie on the wall
		}
		const FVector& Trim = Side == 0 ? TrimFront : TrimBack;
		UInstancedStaticMeshComponent* Into = Side == 0 ? Trims : TrimsBack;
		auto Run = [&](float Foot, float High, float Deep, bool bUpsideDown)
		{
			// turned by half a circle around Z on the back, around X when it hangs from the ceiling
			const FRotator Turn(0.f, Side == 0 ? 0.f : 180.f, bUpsideDown ? 180.f : 0.f);
			for (const FVector2f& Piece : BFWallShape::Spans(0.f, Width, Foot + High * 0.5f, true, Cut[Side], 1.f))
			{
				if (Piece.Y - Piece.X > 1.5f)
				{
					Into->AddInstance(FTransform(Turn, FVector(Out * (Thickness * 0.5f - 0.05f), (Piece.X + Piece.Y) * 0.5f - Width * 0.5f, bUpsideDown ? Foot + High : Foot),
						FVector(Deep, Piece.Y - Piece.X, High) / Bounds));
				}
			}
		};
		if (Trim.X > 0.0)
		{
			Run(0.f, Trim.X, 1.9f, false);
		}
		if (Trim.Y > 0.0)
		{
			Run(Trim.Y - 2.6f, 5.2f, 3.0f, true);
		}
		if (Trim.Z > 0.0)
		{
			Run(Height - Trim.Z, Trim.Z, Trim.Z * 0.72f, true);
		}
		if (Side == 0 ? bPanelledFront : bPanelledBack)
		{
			// slats of oak from the skirting to the ceiling, with a dark gap between them
			constexpr float Pitch = 8.5f;
			constexpr float Slat = 5.6f;
			const int32 Count = FMath::Max(1, FMath::RoundToInt32(Width / Pitch));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const float U = Width * (Index + 0.5f) / Count;
				const FRotator Turn(0.f, Side == 0 ? 0.f : 180.f, 90.f * Out);
				for (const FVector2f& Piece : BFWallShape::Spans(static_cast<float>(Trim.X), Height - static_cast<float>(Trim.Z), U, false, Cut[Side], 1.f))
				{
					if (Piece.Y - Piece.X > 1.5f)
					{
						Into->AddInstance(FTransform(Turn, FVector(Out * (Thickness * 0.5f - 0.05f), U - Slat * 0.5f - Width * 0.5f, (Piece.X + Piece.Y) * 0.5f), FVector(2.2, Piece.Y - Piece.X, Slat) / Bounds));
					}
				}
			}
		}
	}
}

void ABFWall::BuildProxy()
{
	TArray<const FBFWallHole*> Large;
	for (const FBFWallHole& Hole : Holes)
	{
		if (Hole.Layer == BothSkins && Hole.Radius >= LargeHole)
		{
			Large.Add(&Hole);
		}
	}
	// rows of blocks of about 25 cm, joined where nothing is open
	Proxy->ClearInstances();
	if (bGone)
	{
		return;
	}
	const int32 Columns = FMath::Max(1, FMath::CeilToInt(Width / 25.f));
	const int32 Rows = FMath::Max(1, FMath::CeilToInt(Height / 25.f));
	const float CellU = Width / Columns;
	const float CellV = Height / Rows;
	const float Depth = FMath::Max(1.f, Thickness - 1.f);
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const float V = (Row + 0.5f) * CellV;
		int32 RunStart = -1;
		for (int32 Column = 0; Column <= Columns; ++Column)
		{
			bool bSolid = false;
			if (Column < Columns)
			{
				const FVector2f Cell((Column + 0.5f) * CellU, V);
				bSolid = true;
				for (const FBFWallHole* Hole : Large)
				{
					if (FVector2f::Distance(Cell, Hole->Centre) < Hole->Radius * 0.8f)
					{
						bSolid = false;
						break;
					}
				}
			}
			if (bSolid && RunStart < 0)
			{
				RunStart = Column;
			}
			else if (!bSolid && RunStart >= 0)
			{
				const float U0 = RunStart * CellU;
				const float U1 = Column * CellU;
				Proxy->AddInstance(FTransform(FRotator::ZeroRotator, FVector(0.f, (U0 + U1) * 0.5f - Width * 0.5f, V), FVector(Depth, U1 - U0, CellV) / 100.f));
				RunStart = -1;
			}
		}
	}
}

void ABFWall::BuildFrame()
{
	TArray<const FBFWallHole*> Cut;
	for (const FBFWallHole& Hole : Holes)
	{
		if (Hole.Layer == SteelPlate)
		{
			Cut.Add(&Hole);
		}
	}
	const int32 Signature = bReinforced ? Cut.Num() * 2 + (SteelSide > 0 ? 1 : 0) : -1;
	if (bFrameBuilt && FrameHoles == Signature)
	{
		return;
	}
	bFrameBuilt = true;
	FrameHoles = Signature;
	Bars->ClearInstances();
	Ribs->ClearInstances();
	Props->ClearInstances();
	if (!bReinforced)
	{
		return;
	}

	using namespace BFWallShape;
	const float Side = SteelSide;
	const float HalfWidth = Width * 0.5f;
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	const bool bModels = Library && Library->SteelPlate && Library->SteelLeaf;
	const auto IsCut = [&Cut](float Low, float High)
	{
		return Cut.ContainsByPredicate([Low, High](const FBFWallHole* Hole) { return Hole->Centre.Y + Hole->Radius > Low && Hole->Centre.Y - Hole->Radius < High; });
	};
	// the plates; one that a hard breach has cut is drawn from its holes, bare (Rebuild)
	if (bModels && IsFlat())
	{
		if (Cut.IsEmpty())
		{
			PlacePlate(Ribs, PlateOut, 1.f, Height * 0.5f - 1.f, 0.f, false, Side);
			PlacePlate(Ribs, PlateOut, Height - 1.f, Height * 0.5f - 1.f, 0.f, true, Side);
		}
	}
	else if (bModels)
	{
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Low = Index == 0 ? 0.5f : Height * PlateEdge[Index];
			const float High = Index == 2 ? Height - 1.5f : Height * PlateEdge[Index + 1];
			if (!IsCut(Low, High))
			{
				PlacePlate(Ribs, PlateOut, Low, High - Low, 0.f, false, Side);
			}
		}
	}
	// the bars that lock them, over each joint, where a hard breach has not cut them
	const float Face = Thickness * 0.5f + PlateOut + (bModels ? 5.2f : 0.f);
	const TArray<float> Joints = IsFlat() ? TArray<float>{ Height * 0.5f } : TArray<float>{ Height * PlateEdge[1], Height * PlateEdge[2] };
	for (const float V : Joints)
	{
		if (bModels)
		{
			if (!IsCut(V - 6.f, V + 6.f))
			{
				Bars->AddInstance(FTransform(FRotator(0.f, Side > 0.f ? 0.f : 180.f, 0.f), FVector(Side * Face, 0.f, V), FVector(1.0, (Width - 2.0) / 117.0, 1.0)));
			}
			continue;
		}
		for (const FVector2f& Piece : Spans(2.f, Width - 2.f, V, true, Cut, 0.9f))
		{
			if (Piece.Y - Piece.X > 3.f)
			{
				PlaceBox(Bars, FVector(Side * (Face + BarDepth * 0.5f), (Piece.X + Piece.Y) * 0.5f - HalfWidth, V), FVector(BarDepth, Piece.Y - Piece.X, BarHeight));
			}
		}
	}
	if (IsFlat())
	{
		return;
	}
	// two props down to the floor
	for (const float U : { Width * 0.22f, Width * 0.78f })
	{
		bool bCutOff = false;
		for (const FBFWallHole* Hole : Cut)
		{
			bCutOff |= FVector2f::Distance(FVector2f(U, PropTop), Hole->Centre) < Hole->Radius + 8.f;
		}
		if (bCutOff)
		{
			continue;
		}
		if (bModels && Library->SteelProp)
		{
			Props->AddInstance(FTransform(FRotator(0.f, Side > 0.f ? 0.f : 180.f, 0.f), FVector(Side * Face, U - HalfWidth, 0.f)));
			continue;
		}
		const FVector Top(Side * (Face + BarDepth), U - HalfWidth, PropTop);
		const FVector Foot(Side * (Face + PropReach), U - HalfWidth, PropThickness * 0.5f);
		PlaceBox(Props, (Top + Foot) * 0.5f, FVector(PropThickness, PropThickness, FVector::Dist(Top, Foot)), FRotationMatrix::MakeFromZ(Top - Foot).Rotator());
	}
}

// ---- damage ----

void ABFWall::AddHole(const FVector2f& At, float Radius, uint8 Layer, int8 Way)
{
	if (Holes.Num() >= MaxHoles)
	{
		if (Radius < 5.f)
		{
			return; // full of bullet holes: the new ones fall into the old
		}
		const int32 Small = Holes.IndexOfByPredicate([](const FBFWallHole& Hole) { return Hole.Radius < 5.f; });
		if (Small == INDEX_NONE)
		{
			return;
		}
		Holes.RemoveAt(Small);
		if (Small < Shown)
		{
			--Shown;
		}
	}
	FBFWallHole& Hole = Holes.AddDefaulted_GetRef();
	Hole.Centre = At;
	Hole.Radius = Radius;
	Hole.Layer = Layer;
	Hole.Seed = NextSeed++;
	Hole.Way = Way;
	MarkDirty();
	ForceNetUpdate();
}

bool ABFWall::IsOpenIn(uint8 Layer, const FVector2f& At) const
{
	for (const FBFWallHole& Hole : Holes)
	{
		const bool bThisLayer = Hole.Layer == Layer || (Hole.Layer == BothSkins && Layer != SteelPlate);
		if (bThisLayer && FVector2f::DistSquared(Hole.Centre, At) < FMath::Square(Hole.Radius * 0.72f))
		{
			return true;
		}
	}
	return false;
}

bool ABFWall::Shot(const FHitResult& Hit, const FVector& Direction, FVector& OutExit, float Force, bool bPellet)
{
	OutExit = Hit.ImpactPoint;
	if (!HasAuthority())
	{
		return false;
	}
	const FTransform& Frame = GetActorTransform();
	const FVector P = Frame.InverseTransformPosition(Hit.ImpactPoint);
	const FVector D = Frame.InverseTransformVectorNoScale(Direction).GetSafeNormal();
	const float Half = Thickness * 0.5f;
	if (bGone)
	{
		return true;
	}
	if (bReinforced && P.X * SteelSide > Half + 0.1f)
	{
		return false; // on the steel: sparks and nothing more
	}
	if (Hit.GetComponent() == Studs)
	{
		return false; // a joist
	}
	const float Wide = bPellet ? 1.7f : 1.f; // a pellet tears more than it pierces
	if (FMath::Abs(D.X) < 0.08f)
	{
		// along the wall: it scores the board and stops
		AddHole(FVector2f(P.Y + Width * 0.5f, P.Z), FMath::FRandRange(1.4f, 2.2f), P.X >= 0.f ? FrontSkin : BackSkin);
		return false;
	}
	const bool bForward = D.X < 0.f; // from the front towards the back
	const uint8 Order[2] = { bForward ? FrontSkin : BackSkin, bForward ? BackSkin : FrontSkin };
	// the trace met the first skin, or the second through a hole already open in the first
	const int32 First = (P.X >= 0.f) == bForward ? 0 : 1;
	for (int32 k = First; k < 2; ++k)
	{
		const uint8 Skin = Order[k];
		const float PlaneX = Skin == FrontSkin ? Half - SkinThickness * 0.5f : -Half + SkinThickness * 0.5f;
		const FVector At = P + D * ((PlaneX - P.X) / D.X);
		const FVector2f OnWall(At.Y + Width * 0.5f, At.Z);
		if (!IsOpenIn(Skin, OnWall))
		{
			// a small hole where it goes in, a larger one where it tears out
			AddHole(OnWall, Wide * (k == First ? FMath::FRandRange(1.2f, 2.0f) : FMath::FRandRange(2.0f, 3.4f)), Skin);
		}
	}
	const float FarX = bForward ? -Half : Half;
	OutExit = Frame.TransformPosition(P + D * ((FarX - P.X) / D.X));
	const bool bSteelBehind = bReinforced && (bForward ? SteelSide < 0 : SteelSide > 0);
	if (bSteelBehind)
	{
		// through a hard breach it goes on
		const float SteelX = FarX + (bForward ? -1.f : 1.f) * (BFWallShape::SteelGap + BFWallShape::SteelThickness * 0.5f);
		const FVector At = P + D * ((SteelX - P.X) / D.X);
		return IsOpenIn(SteelPlate, FVector2f(At.Y + Width * 0.5f, At.Z));
	}
	Weaken(Force * (bPellet ? BFWallShape::PelletCost : BFWallShape::BulletCost), Direction);
	return true;
}

ABFWall* ABFWall::FindBoardsAhead(const UWorld* World, const FVector& From, const FVector& Direction, float Range, FVector& OutPoint)
{
	ABFWall* Best = nullptr;
	double Nearest = Range;
	for (TActorIterator<ABFWall> It(World); It; ++It)
	{
		if (It->IsGone() || It->IsReinforced() || (It->Kind != EBFPanel::Hatch && !It->IsBarricade()))
		{
			continue;
		}
		const FTransform& Frame = It->GetActorTransform();
		const FVector P = Frame.InverseTransformPosition(From);
		const FVector D = Frame.InverseTransformVectorNoScale(Direction);
		if (P.X * D.X >= 0.0)
		{
			continue; // going away from it, or along it
		}
		const double Far = FMath::Max(0.0, (FMath::Abs(P.X) - It->Thickness * 0.5) / FMath::Abs(D.X));
		const FVector At = P + D * Far;
		if (Far <= Nearest && FMath::Abs(At.Y) < It->Width * 0.5 && At.Z > 0.0 && At.Z < It->Height)
		{
			Nearest = Far;
			Best = *It;
			OutPoint = From + Direction * Far;
		}
	}
	return Best;
}

void ABFWall::Punch(const FVector& Point, const FVector& Direction)
{
	if (!HasAuthority() || bGone || IsSteelAt(Point))
	{
		return;
	}
	const FTransform& Frame = GetActorTransform();
	const FVector P = Frame.InverseTransformPosition(Point);
	const FVector D = Frame.InverseTransformVectorNoScale(Direction).GetSafeNormal();
	const uint8 Hit = P.X >= 0.f ? FrontSkin : BackSkin;
	const FVector2f At(P.Y + Width * 0.5f, P.Z);
	if (Kind == EBFPanel::Hatch || IsBarricade())
	{
		if (IsBarricade())
		{
			AddHole(At, FMath::FRandRange(17.f, 21.f), BothSkins, D.X >= 0.0 ? 1 : -1);
		}
		else
		{
			AddHole(At, FMath::FRandRange(9.f, 12.f), Hit);
		}
		Weaken(BFWallShape::BlowCost, Direction);
		return;
	}
	AddHole(At, FMath::FRandRange(12.f, 15.f), Hit);
	// on through the other skin, unless the blow came from inside the wall (through a hole) or steel is behind it
	const bool bTowardOther = Hit == FrontSkin ? D.X < 0.f : D.X > 0.f;
	const bool bSteelBehind = bReinforced && (Hit == FrontSkin ? SteelSide < 0 : SteelSide > 0);
	const bool bOnOuterFace = FMath::Abs(P.X) > Thickness * 0.5f - SkinThickness * 0.5f;
	if (bTowardOther && !bSteelBehind && bOnOuterFace)
	{
		AddHole(At + FVector2f(FMath::FRandRange(-3.f, 3.f), FMath::FRandRange(-3.f, 3.f)), FMath::FRandRange(8.f, 11.f), Hit == FrontSkin ? BackSkin : FrontSkin);
	}
}

void ABFWall::Blast(const FVector& Point, float Radius, bool bHard)
{
	if (!HasAuthority() || bGone)
	{
		return;
	}
	Radius = FMath::Clamp(Radius, 10.f, 200.f);
	const FVector Local = GetActorTransform().InverseTransformPosition(Point);
	const FVector2f At(static_cast<float>(Local.Y) + Width * 0.5f, FMath::Clamp(static_cast<float>(Local.Z), 0.f, Height));
	const uint8 Near = Local.X >= 0.f ? FrontSkin : BackSkin;
	FRandomStream Rand(NextSeed * 31 + 7);
	if (bReinforced && !bHard)
	{
		// a normal charge does not open steel: it only tears the plasterboard on its side, when the steel is on the other
		const bool bOnSteelSide = (Near == FrontSkin) == (SteelSide > 0);
		if (!bOnSteelSide)
		{
			AddHole(At, Radius * 0.55f, Near);
			for (int32 i = 0; i < 3; ++i)
			{
				const float Angle = Rand.FRandRange(0.f, UE_TWO_PI);
				AddHole(At + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius * 0.5f, Radius * Rand.FRandRange(0.22f, 0.36f), Near);
			}
		}
		return;
	}
	if (Kind == EBFPanel::Hatch || IsBarricade())
	{
		BreakDown((GetActorLocation() - Point).GetSafeNormal());
		return;
	}
	if (Kind == EBFPanel::Floor)
	{
		// round, in the boards and the plaster; the joists stay
		AddHole(At, Radius, BothSkins);
		for (int32 i = 0; i < 5; ++i)
		{
			const float Angle = UE_TWO_PI * (i + Rand.FRand()) / 5.f;
			AddHole(At + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius * 0.85f, Radius * Rand.FRandRange(0.3f, 0.5f), i % 2 ? BothSkins : Near);
		}
		return;
	}
	// a column of holes: as wide as the charge, as tall as a person, down to the floor when it is close to it
	const float Step = Radius * 0.75f;
	const float Low = FMath::Max(At.Y - Radius * 1.6f, Radius * 0.6f);
	const float High = FMath::Max(Low, FMath::Min(At.Y + Radius * 1.6f, Height - Radius * 0.6f));
	for (float V = Low; V <= High + 0.1f; V += Step)
	{
		AddHole(FVector2f(At.X + Rand.FRandRange(-0.08f, 0.08f) * Radius, V), Radius * Rand.FRandRange(0.92f, 1.05f), BothSkins);
		if (bReinforced)
		{
			AddHole(FVector2f(At.X, V), Radius * 0.9f, SteelPlate);
		}
	}
	// torn edges, different on the two sides
	for (const uint8 Skin : { FrontSkin, BackSkin })
	{
		for (int32 i = 0; i < 4; ++i)
		{
			const float Angle = Rand.FRandRange(0.f, UE_TWO_PI);
			const FVector2f Edge(At.X + FMath::Cos(Angle) * Radius * 0.95f, Rand.FRandRange(Low, High) + FMath::Sin(Angle) * Radius * 0.6f);
			AddHole(Edge, Radius * Rand.FRandRange(0.22f, 0.4f), Skin);
		}
	}
}

int32 ABFWall::BlastAround(UWorld* World, const FVector& Point, float Radius, bool bHard)
{
	int32 Count = 0;
	if (!World)
	{
		return 0;
	}
	for (TActorIterator<ABFWall> It(World); It; ++It)
	{
		ABFWall* Wall = *It;
		const FVector Local = Wall->GetActorTransform().InverseTransformPosition(Point);
		const bool bOnWall = FMath::Abs(Local.X) < Wall->Thickness * 0.5f + 40.f
			&& FMath::Abs(Local.Y) < Wall->Width * 0.5f + Radius * 1.1f
			&& Local.Z > -Radius && Local.Z < Wall->Height + Radius;
		if (bOnWall && !Wall->bGone)
		{
			Wall->Blast(Point, Radius, bHard);
			++Count;
		}
	}
	return Count;
}

void ABFWall::Reinforce(const FVector& Toward)
{
	if (!HasAuthority() || bReinforced || bGone || Kind == EBFPanel::Floor || IsBarricade())
	{
		return;
	}
	Rise.bOn = false;
	SteelSide = GetActorTransform().InverseTransformPosition(Toward).X >= 0.f ? 1 : -1;
	bReinforced = true;
	MarkDirty();
	ForceNetUpdate();
	PlaySteel();
	bSteelShown = true;
}

void ABFWall::Weaken(float Amount, const FVector& Direction)
{
	if (bGone || bReinforced || (Kind != EBFPanel::Hatch && !IsBarricade()))
	{
		return;
	}
	Strength -= Amount;
	if (Strength <= 0.f)
	{
		BreakDown(Direction);
	}
}

void ABFWall::BreakDown(const FVector& Direction)
{
	if (!HasAuthority() || bGone)
	{
		return;
	}
	bGone = true;
	bGoneShown = true;
	bReinforced = false;
	Rise.bOn = false;
	Strength = 0.f;
	GoneWay = Direction.GetSafeNormal();
	Holes.Reset();
	Shown = 0;
	MarkDirty();
	Rebuild(); // at once: whoever stands on it falls, whoever is behind it can be seen
	ForceNetUpdate();
	PlayGone(true);
	// boards that crash down are heard by whoever is in the house
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (Match && (Match->GetPhase() == EBFPhase::Action || Match->GetPhase() == EBFPhase::Planted))
	{
		ABFBotController::HearShot(GetWorld(), GetMiddle(), EBFSide::Attack);
	}
}

void ABFWall::PutUp()
{
	if (!HasAuthority() || !IsBarricade())
	{
		return;
	}
	bGone = false;
	bGoneShown = false;
	Strength = 100.f;
	Holes.Reset();
	Shown = 0;
	MarkDirty();
	Rebuild();
	ForceNetUpdate();
	// a leaf in the same opening goes to the other side and stays there
	for (TActorIterator<ABFDoor> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->Leaf->GetComponentTransform().GetLocation(), GetMiddle()) < 170.f && FindBarricade(GetWorld(), It->GetOpening(), 75.f) == this)
		{
			It->SetOpenState(ABFDoor::ComputeSwingDirection(It->GetActorTransform(), GetMiddle()));
		}
	}
}

void ABFWall::PrepareAll(UWorld* World, bool bBarricades)
{
	for (TActorIterator<ABFWall> It(World); It; ++It)
	{
		if (It->IsBarricade() && It->bStartsUp && bBarricades && It->bGone)
		{
			It->PutUp();
		}
	}
}

ABFWall* ABFWall::FindBarricade(const UWorld* World, const FVector& Where, float Reach)
{
	ABFWall* Best = nullptr;
	double Nearest = Reach;
	for (TActorIterator<ABFWall> It(World); It; ++It)
	{
		const double Distance = It->IsBarricade() ? FVector::Dist2D(It->GetMiddle(), Where) : UE_BIG_NUMBER;
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Best = *It;
		}
	}
	return Best;
}

void ABFWall::OnRep_Gone()
{
	MarkDirty();
	if (bGone && !bGoneShown)
	{
		PlayGone(true);
	}
	bGoneShown = bGone;
}

void ABFWall::OnRep_Rise()
{
	SetActorTickEnabled(true);
}

float ABFWall::GetRiseAlpha() const
{
	const AGameStateBase* State = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return Rise.bOn && State ? FMath::Clamp(static_cast<float>(State->GetServerWorldTimeSeconds() - Rise.Start) / FMath::Max(Rise.Seconds, 0.1f), 0.f, 1.f) : 0.f;
}

// ---- what the others see and hear ----

void ABFWall::BuildRise()
{
	using namespace BFWallShape;
	const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get();
	const FBFSurfaceSounds* Stuff = Sounds ? Sounds->FindSurfaceByName(IsBarricade() ? TEXT("Wood") : TEXT("Metal")) : nullptr;
	const auto Clank = [&](float Volume, float Pitch, float At = 0.4f)
	{
		if (Stuff && GetNetMode() != NM_DedicatedServer)
		{
			UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Stuff->Impacts), FromWall(FVector2f(Width * 0.5f, Height * At), Rise.Side * Thickness), Volume, Pitch);
		}
	};
	if (!Rise.bOn)
	{
		if (RiseStage >= 0)
		{
			RiseStage = -1;
			Rising->ClearInstances();
			if (!bReinforced)
			{
				bFrameBuilt = false;
				BuildFrame(); // the bar and the props that were on their way
			}
			if (!bReinforced && !IsBarricade())
			{
				Clank(0.6f, 0.75f); // let go: it folds up again
			}
		}
		return;
	}
	const float Alpha = GetRiseAlpha();
	int32 Stage = 0;
	Rising->ClearInstances();
	if (IsBarricade())
	{
		if (!bGone)
		{
			// taken down: a lever under the boards, twice, before they come away
			Stage = Alpha > 0.68f ? 2 : Alpha > 0.3f ? 1 : 0;
			if (Stage > FMath::Max(RiseStage, 0))
			{
				Clank(0.7f, 0.62f + 0.1f * Stage, 0.3f * Stage);
			}
			RiseStage = Stage;
			return;
		}
		// one after the other, from the battens up: each is brought near, turned, and knocked into its place
		const TArray<FBoard> Boards = GetBoards();
		const float Step = 0.80f / Boards.Num();
		const float Flight = FMath::Max(0.10f, Step * 1.3f);
		for (int32 Index = 0; Index < Boards.Num(); ++Index)
		{
			const float Way = FMath::Clamp((Alpha - 0.03f - Step * Index) / Flight, 0.f, 1.f);
			if (Way <= 0.f)
			{
				break;
			}
			Stage += Way >= 1.f ? 1 : 0;
			const FBoard& One = Boards[Index];
			const float Off = 1.f - Way * Way;
			const double Roll = FMath::RadiansToDegrees(FMath::Atan2(One.Grain.Y, One.Grain.X));
			PlaceBox(Rising, FVector(0.5 * (One.FrontX + One.BackX) + Rise.Side * 26.0 * Off, One.Middle.X - Width * 0.5 + 6.0 * Off, One.Middle.Y - 9.0 * Off),
				FVector(FMath::Abs(One.FrontX - One.BackX), 2.0 * One.Long, 2.0 * One.Wide), FRotator(-14.0 * Off * Rise.Side, 0.0, -Roll + 7.0 * Off * (Index % 2 ? 1.0 : -1.0)));
		}
		if (Stage != RiseStage)
		{
			if (Stage > RiseStage && Stage > 0)
			{
				Clank(FMath::FRandRange(0.45f, 0.62f), FMath::FRandRange(0.95f, 1.25f), 0.1f + 0.8f * Stage / Boards.Num());
			}
			RiseStage = Stage;
		}
		return;
	}

	const auto Share = [Alpha](float From, float To, float Hard = 2.2f)
	{
		return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((Alpha - From) / FMath::Max(To - From, 0.01f), 0.f, 1.f), Hard);
	};
	const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get();
	if (Library && Library->SteelPlate && Library->SteelLeaf)
	{
		const float Side = Rise.Side;
		Bars->ClearInstances();
		Props->ClearInstances();
		const float Face = Thickness * 0.5f + PlateOut + 5.2f;
		const FRotator Look(0.f, Side > 0.f ? 0.f : 180.f, 0.f);
		const FVector BarScale(1.0, (Width - 2.0) / 117.0, 1.0);
		if (IsFlat())
		{
			// two leaves that swing up on the two edges of the hatch, then the bar across them
			for (int32 Index = 0; Index < 2; ++Index)
			{
				if (Alpha >= PlateFrom[Index])
				{
					Stage = Index + 1;
					const float Way = FMath::Square(FMath::Clamp((Alpha - PlateFrom[Index]) / (PlateTo[Index] - PlateFrom[Index]), 0.f, 1.f));
					PlacePlate(Rising, PlateOut, Index == 0 ? 1.f : Height - 1.f, Height * 0.5f - 1.f, 88.f * (1.f - Way), Index == 1, Side);
				}
			}
			if (Alpha >= PlateFrom[2])
			{
				Stage = 3;
				Bars->AddInstance(FTransform(Look, FVector(Side * (Face + 24.f * (1.f - Share(PlateFrom[2], PlateTo[2]))), 0.f, Height * 0.5f), BarScale));
			}
		}
		else
		{
			// the pack of three is tipped up against the wall; the second and the third slide up in front of the one below and are
			// pushed in; bars over the joints, then the props
			const float Tip = 1.f - FMath::Square(FMath::Clamp(Alpha / PlateTo[0], 0.f, 1.f));
			Stage = Alpha >= PlateTo[0] ? 1 : 0;
			for (int32 Index = 0; Index < 3; ++Index)
			{
				const float Tall = Height * (PlateEdge[Index + 1] - PlateEdge[Index]) - (Index == 0 ? 0.5f : Index == 2 ? 1.5f : 0.f);
				const float Way = Index == 0 ? 1.f : Share(PlateFrom[Index], FMath::Lerp(PlateFrom[Index], PlateTo[Index], 0.8f));
				const float In = Index == 0 ? 1.f : Share(FMath::Lerp(PlateFrom[Index], PlateTo[Index], 0.78f), PlateTo[Index]);
				PlacePlate(Rising, PlateOut + 6.4f * Index * (1.f - In), FMath::Lerp(0.5f, Index == 0 ? 0.5f : Height * PlateEdge[Index], Way), Tall, 62.f * Tip, false, Side);
				Stage += Index > 0 && Alpha >= PlateTo[Index] ? 1 : 0;
			}
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const float From = PlateTo[Index + 1] - 0.01f;
				if (Alpha > From)
				{
					Bars->AddInstance(FTransform(Look, FVector(Side * (Face + 20.f * (1.f - Share(From, From + 0.07f))), 0.f, Height * PlateEdge[Index + 1]), BarScale));
				}
			}
			if (Alpha > 0.86f)
			{
				const float Down = 1.f - Share(0.86f, 0.96f, 3.f);
				for (const float U : { Width * 0.22f, Width * 0.78f })
				{
					Props->AddInstance(FTransform(Look, FVector(Side * Face, U - Width * 0.5f, 34.f * Down)));
				}
			}
		}
		bFrameBuilt = false; // what stands at the end is placed again
	}
	else
	{
		const float Face = Thickness * 0.5f + SteelGap;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (Alpha < PlateFrom[Index])
			{
				break;
			}
			Stage = Index + 1;
			const float Way = Share(PlateFrom[Index], PlateTo[Index]);
			const float Low = Height * PlateEdge[Index];
			const float Tall = Height * (PlateEdge[Index + 1] - PlateEdge[Index]);
			// the first one opens up from the floor, the others slide out from behind the one before
			const float Shown3 = Index == 0 ? FMath::Max(2.f, Tall * Way) : Tall;
			const float Bottom = Index == 0 ? 2.f : FMath::Lerp(Low - Tall, Low, Way);
			PlaceBox(Rising, FVector(Rise.Side * (Face + SteelThickness * (0.5f + Index)), 0.f, FMath::Max(2.f, Bottom) + Shown3 * 0.5f), FVector(SteelThickness, Width - 3.f, Shown3));
		}
	}
	Stage += Alpha > 0.88f ? 1 : 0; // the bolts
	if (Stage != RiseStage)
	{
		RiseStage = Stage;
		Clank(0.45f + 0.1f * Stage, 1.25f - 0.14f * Stage);
	}
}

void ABFWall::PlayGone(bool bBroken)
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || GetGameTimeSinceCreation() < 1.f)
	{
		return;
	}
	const FVector Out = FVector(GoneWay).IsNearlyZero() ? GetActorForwardVector() : FVector(GoneWay);
	for (const FVector2f& At : { FVector2f(0.3f, 0.3f), FVector2f(0.7f, 0.35f), FVector2f(0.5f, 0.6f), FVector2f(0.3f, 0.8f), FVector2f(0.7f, 0.75f) })
	{
		ABFImpactEffect::SpawnBurst(GetWorld(), FromWall(FVector2f(Width, Height) * At, 0.f), Out, ABFImpactEffect::KindOf(TEXT("Wood")));
	}
	if (bBroken && (IsBarricade() || Kind == EBFPanel::Hatch))
	{
		TArray<FTransform> Pieces;
		const TArray<BFWallShape::FBoard> Boards = GetBoards();
		const int32 Step = FMath::Max(1, Boards.Num() / 7);
		for (int32 Index = 0; Index < Boards.Num(); Index += Step)
		{
			const BFWallShape::FBoard& One = Boards[Index];
			const double Roll = FMath::RadiansToDegrees(FMath::Atan2(One.Grain.Y, One.Grain.X));
			for (const double Along : { -0.5, 0.5 })
			{
				const FVector2d P = One.At(One.Long * (Along + FMath::FRandRange(-0.15f, 0.15f)), 0.0);
				Pieces.Add(FTransform(FRotator(0.0, FMath::RandBool() ? 0.0 : 180.0, -Roll), FVector(One.FrontX, P.X - Width * 0.5, P.Y),
					FVector(1.0, FMath::Clamp(One.Long / 50.0, 0.6, 1.3), One.Wide / 8.5)) * GetActorTransform());
			}
		}
		Scatter(Pieces, Out * (IsBarricade() ? 260.f : 90.f));
	}
	const FVector Where = GetMiddle();
	if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get(); Library && bBroken)
	{
		UBFGadgetLibrary::PlayLoudAt(this, Library->DeviceBreak, Where, 0.8f, 0.8f);
	}
	const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get();
	if (const FBFSurfaceSounds* Wood = Sounds ? Sounds->FindSurfaceByName(TEXT("Wood")) : nullptr)
	{
		UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Wood->Impacts), Where, 1.f, 0.6f);
		UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Wood->Impacts), Where + FVector(0.f, 0.f, 40.f), 0.9f, 0.85f);
	}
}

void ABFWall::ShowNewHoles()
{
	Shown = FMath::Min(Shown, Holes.Num());
	const UWorld* World = GetWorld();
	const bool bQuiet = !World || World->GetNetMode() == NM_DedicatedServer || GetGameTimeSinceCreation() < 1.f;
	bool bHeard = false;
	for (; Shown < Holes.Num(); ++Shown)
	{
		const FBFWallHole& Hole = Holes[Shown];
		if (!bQuiet && IsBarricade() && Hole.Layer == BothSkins && Hole.Radius >= 8.f)
		{
			// a blow: what it has taken from the boards lies on the other side
			TArray<FTransform> Pieces;
			for (int32 k = 0; k < 3; ++k)
			{
				Pieces.Add(FTransform(FRotator(0.0, FMath::RandBool() ? 0.0 : 180.0, FMath::FRandRange(-25.f, 25.f)),
					FVector(Hole.Way * 4.0, Hole.Centre.X - Width * 0.5 + FMath::FRandRange(-6.f, 6.f), Hole.Centre.Y + 11.0 * (k - 1)), FVector(1.0, FMath::FRandRange(0.35f, 0.7f), FMath::FRandRange(0.4f, 0.9f))) * GetActorTransform());
			}
			const FVector Push = GetActorTransform().TransformVectorNoScale(FVector(Hole.Way, 0.f, 0.f));
			Scatter(Pieces, Push * 240.f);
			ABFImpactEffect::SpawnBurst(GetWorld(), FromWall(Hole.Centre, Hole.Way * 3.f), Push.IsNearlyZero() ? GetActorForwardVector() : Push, ABFImpactEffect::KindOf(TEXT("Wood")));
			continue;
		}
		if (bQuiet || Hole.Layer != BothSkins || Hole.Radius < BFWallShape::Breach)
		{
			continue;
		}
		// a charge: a cloud on both sides and pieces of board
		const float Half = Thickness * 0.5f;
		for (const float Side : { 1.f, -1.f })
		{
			const FVector Where = FromWall(Hole.Centre, Side * (Half + 4.f));
			const FVector Out = GetActorTransform().TransformVectorNoScale(FVector(Side, 0.f, 0.f));
			ABFImpactEffect::SpawnBurst(GetWorld(), Where, Out, EBFImpact::Dust);
			ABFImpactEffect::SpawnBurst(GetWorld(), Where + FVector(0.f, 0.f, Hole.Radius * 0.4f), Out, EBFImpact::Dust);
		}
		if (!bHeard)
		{
			bHeard = true;
			const FVector Where = FromWall(Hole.Centre, 0.f);
			if (const UBFGadgetLibrary* Library = UBFGadgetLibrary::Get())
			{
				UBFGadgetLibrary::PlayLoudAt(this, Library->DeviceBreak, Where, 1.f);
			}
			if (const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get())
			{
				if (const FBFSurfaceSounds* Plaster = Sounds->FindSurfaceByName(Kind == EBFPanel::Wall ? TEXT("Plaster") : TEXT("Wood")))
				{
					UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Plaster->Impacts), Where, 1.f, 0.6f);
					UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Plaster->Impacts), Where + FVector(0.f, 0.f, 50.f), 0.9f, 0.8f);
				}
			}
		}
	}
}

void ABFWall::PlaySteel()
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || GetGameTimeSinceCreation() < 1.f)
	{
		return;
	}
	if (const UBFSoundLibrary* Sounds = UBFSoundLibrary::Get())
	{
		if (const FBFSurfaceSounds* Metal = Sounds->FindSurfaceByName(TEXT("Metal")))
		{
			const FVector Where = FromWall(FVector2f(Width * 0.5f, 120.f), SteelSide * Thickness);
			UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Metal->Impacts), Where, 0.9f, 0.7f);
			UBFSoundLibrary::PlayAt(this, UBFSoundLibrary::Pick(Metal->Impacts), Where + FVector(0.f, 0.f, 70.f), 0.75f, 0.55f);
		}
	}
}

// ---- questions ----

bool ABFWall::IsDamaged() const
{
	for (const FBFWallHole& Hole : Holes)
	{
		if (Hole.Radius >= BFWallShape::Breach)
		{
			return true;
		}
	}
	const float Whole = Width * Height;
	return LayerArea[0] < Whole * 0.97f || LayerArea[1] < Whole * 0.97f;
}

bool ABFWall::IsOpenAt(const FVector& Point) const
{
	if (bGone)
	{
		return true;
	}
	const FVector2f At = ToWall(Point);
	return IsOpenIn(FrontSkin, At) && IsOpenIn(BackSkin, At) && (!bReinforced || IsOpenIn(SteelPlate, At));
}

bool ABFWall::IsSteelAt(const FVector& Point) const
{
	if (!bReinforced)
	{
		return false;
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(Point);
	return Local.X * SteelSide > Thickness * 0.5f + 0.1f && !IsOpenIn(SteelPlate, ToWall(Point));
}

FName ABFWall::GetSurfaceAt(const FVector& Point) const
{
	if (IsSteelAt(Point))
	{
		return FName(TEXT("Metal"));
	}
	// boards on top of a floor, plaster under it
	const bool bAbove = GetActorTransform().InverseTransformPosition(Point).X > 0.0;
	return IsBarricade() || (IsFlat() && bAbove) ? FName(TEXT("Wood")) : FName(TEXT("Plaster"));
}

float ABFWall::GetLayerArea(uint8 Layer) const
{
	return Layer == SteelPlate ? LayerArea[2] : Layer <= BackSkin ? LayerArea[Layer] : 0.f;
}

FVector2f ABFWall::ToWall(const FVector& World) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(World);
	return FVector2f(static_cast<float>(Local.Y) + Width * 0.5f, static_cast<float>(Local.Z));
}

FVector ABFWall::FromWall(const FVector2f& Point, float Across) const
{
	return GetActorTransform().TransformPosition(FVector(Across, Point.X - Width * 0.5f, Point.Y));
}

// ---- reinforcing, putting up and taking down ----

bool ABFWall::CanInteract(const ACharacter* User) const
{
	const ABFCharacter* Operator = Cast<ABFCharacter>(User);
	const ABFMatchState* Match = ABFMatchState::Get(this);
	if (!Operator || Operator->IsDown() || !Match || Kind == EBFPanel::Floor || Operator->IsOnRope())
	{
		return false;
	}
	const EBFPhase Phase = Match->GetPhase();
	const bool bFree = Phase == EBFPhase::Free; // free training: anyone, as often as they like
	const bool bTime = bFree || (Operator->GetSide() == EBFSide::Defense && (Phase == EBFPhase::Droning || Phase == EBFPhase::Action || Phase == EBFPhase::Planted));
	if (IsBarricade())
	{
		if (!bTime || !bGone)
		{
			return bTime;
		}
		// nobody in the way of the boards
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BFBarricade), false, this);
		return !GetWorld()->OverlapAnyTestByObjectType(GetMiddle(), GetActorQuat(), FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeBox(FVector(Thickness * 0.5f, Width * 0.5f - 4.f, Height * 0.5f - 4.f)), Params);
	}
	if (!bCanReinforce || bReinforced || bGone || IsDamaged() || (Rise.bOn && Riser.IsValid() && Riser.Get() != User))
	{
		return false;
	}
	if (Kind == EBFPanel::Hatch && Operator->GetActorLocation().Z > GetActorLocation().Z && RoomFront.IsNone())
	{
		return false; // from the roof nobody does it: the steel goes underneath
	}
	return bFree || (bTime && Phase != EBFPhase::Planted && Match->GetReinforcements() > 0);
}

FText ABFWall::GetInteractPrompt(const ACharacter* User) const
{
	if (IsBarricade())
	{
		return bGone ? LOCTEXT("Barricade", "TIENI PREMUTO: MONTA LA BARRICATA") : LOCTEXT("Unbarricade", "TIENI PREMUTO: TOGLI LA BARRICATA");
	}
	const ABFMatchState* Match = ABFMatchState::Get(this);
	const FText What = Kind == EBFPanel::Hatch ? LOCTEXT("ReinforceHatch", "TIENI PREMUTO: RINFORZA LA BOTOLA") : LOCTEXT("Reinforce", "TIENI PREMUTO: RINFORZA IL MURO");
	if (Match && Match->GetPhase() != EBFPhase::Free)
	{
		return FText::Format(LOCTEXT("ReinforceLeft", "{0} ({1} RINFORZI)"), What, Match->GetReinforcements());
	}
	return What;
}

float ABFWall::GetHoldSeconds(const ACharacter* User) const
{
	return !IsBarricade() ? BFMatch::ReinforceSeconds : bGone ? BFMatch::BarricadeSeconds : BFMatch::UnbarricadeSeconds;
}

FText ABFWall::GetHoldText(const ACharacter* User) const
{
	if (IsBarricade())
	{
		return bGone ? LOCTEXT("Barricading", "MONTO LA BARRICATA") : LOCTEXT("Unbarricading", "TOLGO LA BARRICATA");
	}
	return Kind == EBFPanel::Hatch ? LOCTEXT("ReinforcingHatch", "RINFORZO LA BOTOLA") : LOCTEXT("Reinforcing", "RINFORZO IL MURO");
}

void ABFWall::OnHoldStarted(ACharacter* User)
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	if (!HasAuthority() || !User || !State)
	{
		return;
	}
	Riser = User;
	Rise.bOn = true;
	RiseStage = -1;
	Rise.Side = GetActorTransform().InverseTransformPosition(User->GetActorLocation()).X >= 0.0 ? 1 : -1;
	Rise.Seconds = GetHoldSeconds(User);
	Rise.Start = State->GetServerWorldTimeSeconds();
	ForceNetUpdate();
	OnRep_Rise();
}

void ABFWall::ShowRise(const FVector& Toward, float Alpha)
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	if (HasAuthority() && State)
	{
		constexpr float Slow = 100000.f;
		Rise.bOn = true;
		Rise.Side = GetActorTransform().InverseTransformPosition(Toward).X >= 0.0 ? 1 : -1;
		Rise.Seconds = Slow;
		Rise.Start = State->GetServerWorldTimeSeconds() - FMath::Clamp(Alpha, 0.f, 1.f) * Slow;
		ForceNetUpdate();
		OnRep_Rise();
	}
}

void ABFWall::OnHoldEnded(ACharacter* User, bool bDone)
{
	if (HasAuthority() && Rise.bOn)
	{
		Rise.bOn = false;
		ForceNetUpdate();
		OnRep_Rise();
	}
}

void ABFWall::Interact(ACharacter* User)
{
	if (!HasAuthority() || !User || !CanInteract(User))
	{
		return;
	}
	if (IsBarricade())
	{
		if (bGone)
		{
			PutUp();
			PlayGone(false); // the same boards, without the crash
		}
		else
		{
			BreakDown(GetActorLocation() - User->GetActorLocation());
		}
		return;
	}
	ABFGameMode* Mode = GetWorld()->GetAuthGameMode<ABFGameMode>();
	if (Mode && !Mode->TakeReinforcement())
	{
		return;
	}
	Reinforce(User->GetActorLocation());
}

#undef LOCTEXT_NAMESPACE
