#pragma once

// How the panels are drawn: outlines of the holes, layers, boards. Only for BFWall.cpp.

#include "BoxTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ConstrainedDelaunay2.h"
#include "Curve/GeneralPolygon2.h"
#include "Curve/PolygonIntersectionUtils.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "Polygon2.h"
#include "World/BFWall.h"

namespace BFWallShape
{
	using namespace UE::Geometry;

	/** The steel plate stands this far from the plasterboard and is this thick. */
	constexpr float SteelGap = 0.25f;
	constexpr float SteelThickness = 1.0f;
	/** The drawn plates stand this far from the plasterboard, in front of the plain ones that stop the bullets. */
	constexpr float PlateOut = 2.0f;
	/** The frame of the reinforcement, out from the plate. */
	constexpr float BarDepth = 4.f;
	constexpr float BarHeight = 7.f;
	constexpr float ChannelWidth = 5.f;
	constexpr float RibDepth = 2.5f;
	constexpr float RibWidth = 4.f;
	/** Props: from this height on the plate down to the floor, this far out. */
	constexpr float PropTop = 95.f;
	constexpr float PropReach = 48.f;
	constexpr float PropThickness = 5.f;
	constexpr float StudWidth = 4.5f;
	/** Holes at least this large make a wall that cannot be reinforced any more. */
	constexpr float Breach = 20.f;
	/** The boards of a barricade: how wide, the gap between them. */
	constexpr float Plank = 22.5f;
	constexpr float PlankGap = 0.6f;
	/** The boards of a floor, as in its picture. */
	constexpr float FloorBoard = 20.f;
	/** What a blow, a bullet (for each point of damage) and a pellet take from a hatch or a barricade, out of 100. */
	constexpr float BlowCost = 34.f;
	constexpr float BulletCost = 0.09f;
	constexpr float PelletCost = 0.35f;
	/** The three plates of a reinforcement slide one out of the other: when each one starts and stops (share of the time). */
	constexpr float PlateFrom[3] = { 0.06f, 0.32f, 0.58f };
	constexpr float PlateTo[3] = { 0.3f, 0.56f, 0.84f };
	constexpr float PlateEdge[4] = { 0.f, 0.36f, 0.69f, 1.f };

	/** The jagged outline of a hole, always counter-clockwise: the booleans add up the holes that overlap. */
	inline FPolygon2d Outline(const FBFWallHole& Hole)
	{
		FRandomStream Rand(static_cast<int32>(Hole.Seed) * 7919 + 17);
		const int32 Points = FMath::Clamp(FMath::RoundToInt(6.f + Hole.Radius * 0.33f), 7, 22);
		const double Turn = Rand.FRand() * UE_DOUBLE_TWO_PI;
		TArray<FVector2d> Vertices;
		Vertices.Reserve(Points);
		for (int32 i = 0; i < Points; ++i)
		{
			const double Angle = Turn + UE_DOUBLE_TWO_PI * (i + Rand.FRandRange(-0.3f, 0.3f)) / Points;
			const double Reach = Hole.Radius * Rand.FRandRange(0.78f, 1.22f);
			Vertices.Add(FVector2d(Hole.Centre.X + Reach * FMath::Cos(Angle), Hole.Centre.Y + Reach * FMath::Sin(Angle)));
		}
		return FPolygon2d(Vertices);
	}

	inline FPolygon2d Rectangle(double U0, double V0, double U1, double V1)
	{
		return FPolygon2d(TArray<FVector2d>{ FVector2d(U0, V0), FVector2d(U1, V0), FVector2d(U1, V1), FVector2d(U0, V1) });
	}

	/** Takes From..To out of a list of spans (X..Y). */
	inline void CutSpan(TArray<FVector2f>& Spans, float From, float To)
	{
		TArray<FVector2f> Left;
		for (const FVector2f& Span : Spans)
		{
			if (To <= Span.X || From >= Span.Y)
			{
				Left.Add(Span);
				continue;
			}
			if (From > Span.X)
			{
				Left.Add(FVector2f(Span.X, From));
			}
			if (To < Span.Y)
			{
				Left.Add(FVector2f(To, Span.Y));
			}
		}
		Spans = MoveTemp(Left);
	}

	/** Cuts a straight piece (along U at height V, or along V at U) where holes take it, within Share of their radius. */
	inline TArray<FVector2f> Spans(float From, float To, float Across, bool bAlongU, const TArray<const FBFWallHole*>& Holes, float Share)
	{
		TArray<FVector2f> Result = { FVector2f(From, To) };
		for (const FBFWallHole* Hole : Holes)
		{
			const float Reach = Hole->Radius * Share;
			const float Off = FMath::Abs(Across - (bAlongU ? Hole->Centre.Y : Hole->Centre.X));
			if (Off < Reach)
			{
				const float Half = FMath::Sqrt(Reach * Reach - Off * Off);
				const float Mid = bAlongU ? Hole->Centre.X : Hole->Centre.Y;
				CutSpan(Result, Mid - Half, Mid + Half);
			}
		}
		return Result;
	}

	/** A box of the frame: the model (or the cube) stretched from its bounds onto Size, turned by Rotation, at Centre. */
	inline void PlaceBox(UInstancedStaticMeshComponent* Into, const FVector& Centre, const FVector& Size, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		const UStaticMesh* Mesh = Into ? Into->GetStaticMesh() : nullptr;
		if (!Mesh)
		{
			return;
		}
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Scale = Size / Bounds.GetSize().ComponentMax(FVector(0.01));
		Into->AddInstance(FTransform(Rotation, Centre - Rotation.RotateVector(Bounds.GetCenter() * Scale), Scale));
	}

	/** Writes triangles with flat normals, UVs in metres and a material slot each. */
	struct FWriter
	{
		FDynamicMesh3& Mesh;
		FDynamicMeshNormalOverlay* Normals = nullptr;
		FDynamicMeshUVOverlay* UVs = nullptr;
		FDynamicMeshMaterialAttribute* Materials = nullptr;
		/** Only when there are boards: how open, how far from an edge, the tone of the piece (what the materials of the models read). */
		FDynamicMeshColorOverlay* Colours = nullptr;
		TArray<int32> NormalOf;
		TArray<int32> UVOf;
		TArray<int32> ColourOf;

		explicit FWriter(FDynamicMesh3& InMesh, bool bColours = false) : Mesh(InMesh)
		{
			Mesh.EnableAttributes();
			Mesh.Attributes()->EnableMaterialID();
			Normals = Mesh.Attributes()->PrimaryNormals();
			UVs = Mesh.Attributes()->PrimaryUV();
			Materials = Mesh.Attributes()->GetMaterialID();
			if (bColours)
			{
				Mesh.Attributes()->EnablePrimaryColors();
				Colours = Mesh.Attributes()->PrimaryColors();
			}
		}

		int32 Vertex(const FVector3d& Position, const FVector3f& Normal, const FVector2f& UV, const FVector4f& Colour = FVector4f(1.f, 1.f, 0.5f, 1.f))
		{
			const int32 Id = Mesh.AppendVertex(Position);
			if (NormalOf.Num() <= Id)
			{
				NormalOf.SetNum(Id + 1);
				UVOf.SetNum(Id + 1);
				ColourOf.SetNum(Id + 1);
			}
			ColourOf[Id] = Colours ? Colours->AppendElement(Colour) : -1;
			NormalOf[Id] = Normals->AppendElement(Normal);
			UVOf[Id] = UVs->AppendElement(UV);
			return Id;
		}

		/** The engine's triangle faces (C - A) x (B - A) (a left-handed frame): the corners go in the order that faces Facing. */
		void Triangle(int32 A, int32 B, int32 C, const FVector3d& Facing, int32 Material)
		{
			const FVector3d PA = Mesh.GetVertex(A);
			if ((Mesh.GetVertex(C) - PA).Cross(Mesh.GetVertex(B) - PA).Dot(Facing) < 0.0)
			{
				Swap(B, C);
			}
			const int32 Id = Mesh.AppendTriangle(A, B, C);
			if (Id < 0)
			{
				return;
			}
			Normals->SetTriangle(Id, FIndex3i(NormalOf[A], NormalOf[B], NormalOf[C]));
			UVs->SetTriangle(Id, FIndex3i(UVOf[A], UVOf[B], UVOf[C]));
			Materials->SetValue(Id, Material);
			if (Colours)
			{
				Colours->SetTriangle(Id, FIndex3i(ColourOf[A], ColourOf[B], ColourOf[C]));
			}
		}
	};

	struct FLayer
	{
		/** Local X of the face that looks out of the wall, and of the one that looks into it. */
		double OuterX = 0.0;
		double InnerX = 0.0;
		int32 OuterMaterial = 0;
		int32 InnerMaterial = 0;
		int32 EdgeMaterial = 0;
	};

	/** One layer: its board minus its holes, both faces, an edge round every piece and every hole. Returns its area. */
	inline double WriteLayer(FWriter& Out, const FPolygon2d& Board, const TArray<FGeneralPolygon2d>& Cuts, const FLayer& Layer, double HalfWidth)
	{
		const FGeneralPolygon2d Whole(Board);
		TArray<FGeneralPolygon2d> Pieces;
		if (Cuts.IsEmpty() || !PolygonsDifference(MakeArrayView(&Whole, 1), Cuts, Pieces))
		{
			Pieces.Reset();
			Pieces.Add(Whole);
		}
		const FVector3d Out3(Layer.OuterX > Layer.InnerX ? 1.0 : -1.0, 0.0, 0.0);
		const FVector3f OutNormal(Out3);
		auto Place = [HalfWidth](const FVector2d& P, double X) { return FVector3d(X, P.X - HalfWidth, P.Y); };
		auto Metres = [](const FVector2d& P) { return FVector2f(static_cast<float>(P.X / 100.0), static_cast<float>(P.Y / 100.0)); };
		const float Depth = static_cast<float>(FMath::Abs(Layer.OuterX - Layer.InnerX) / 100.0);

		double Area = 0.0;
		for (const FGeneralPolygon2d& Piece : Pieces)
		{
			Area += FMath::Abs(Piece.SignedArea());
			TArray<FVector2d> Points;
			const TArray<FIndex3i> Triangles = ConstrainedDelaunayTriangulateWithVertices(Piece, Points);
			TArray<int32> Front;
			TArray<int32> Back;
			Front.Reserve(Points.Num());
			Back.Reserve(Points.Num());
			for (const FVector2d& P : Points)
			{
				Front.Add(Out.Vertex(Place(P, Layer.OuterX), OutNormal, Metres(P)));
				Back.Add(Out.Vertex(Place(P, Layer.InnerX), -OutNormal, Metres(P)));
			}
			for (const FIndex3i& T : Triangles)
			{
				if (Points.IsValidIndex(T.A) && Points.IsValidIndex(T.B) && Points.IsValidIndex(T.C))
				{
					Out.Triangle(Front[T.A], Front[T.B], Front[T.C], Out3, Layer.OuterMaterial);
					Out.Triangle(Back[T.A], Back[T.B], Back[T.C], -Out3, Layer.InnerMaterial);
				}
			}

			// the edges: the material seen on its side, the gypsum of a torn board
			auto Edge = [&](const FPolygon2d& Loop, bool bHole)
			{
				const TArray<FVector2d>& V = Loop.GetVertices();
				// inside a polygon the material is on the left of a counter-clockwise outline and of a clockwise hole
				const bool bSolidLeft = (Loop.SignedArea() > 0.0) != bHole;
				double Run = 0.0;
				for (int32 i = 0; i < V.Num(); ++i)
				{
					const FVector2d A = V[i];
					const FVector2d B = V[(i + 1) % V.Num()];
					const FVector2d Along = B - A;
					const double Length = Along.Length();
					if (Length < 0.01)
					{
						continue;
					}
					const FVector2d Away = (bSolidLeft ? FVector2d(Along.Y, -Along.X) : FVector2d(-Along.Y, Along.X)) / Length;
					const FVector3d Facing(0.0, Away.X, Away.Y);
					const FVector3f Normal(Facing);
					const float U0 = static_cast<float>(Run / 100.0);
					const float U1 = static_cast<float>((Run + Length) / 100.0);
					const int32 A0 = Out.Vertex(Place(A, Layer.OuterX), Normal, FVector2f(U0, 0.f));
					const int32 B0 = Out.Vertex(Place(B, Layer.OuterX), Normal, FVector2f(U1, 0.f));
					const int32 B1 = Out.Vertex(Place(B, Layer.InnerX), Normal, FVector2f(U1, Depth));
					const int32 A1 = Out.Vertex(Place(A, Layer.InnerX), Normal, FVector2f(U0, Depth));
					Out.Triangle(A0, B0, B1, Facing, Layer.EdgeMaterial);
					Out.Triangle(A0, B1, A1, Facing, Layer.EdgeMaterial);
					Run += Length;
				}
			};
			Edge(Piece.GetOuter(), false);
			for (const FPolygon2d& Hole : Piece.GetHoles())
			{
				Edge(Hole, true);
			}
		}
		return Area;
	}

	// ---- boards ----

	/** A board of a barricade or of a hatch, in the plane of the panel (cm from its lower left corner). */
	struct FBoard
	{
		FVector2d Middle = FVector2d::Zero();
		/** The way its grain runs. */
		FVector2d Grain = FVector2d(1.0, 0.0);
		/** Half its length, half its width. */
		double Long = 50.0;
		double Wide = 8.0;
		/** How much the saw went astray at the two ends. */
		double Slant[2] = { 0.0, 0.0 };
		/** Local X of the face one sees and of the one behind it. */
		double FrontX = 0.0;
		double BackX = 0.0;
		/** Slot of its wood. */
		int32 Material = 0;
		/** Its own tone (0 to 1) and place in the picture. */
		float Tone = 0.5f;
		FVector2f Picture = FVector2f::ZeroVector;
		/** ABFWall::FrontSkin or BackSkin: which holes open it. */
		uint8 Skin = 0;
		/** Nailed on others: it does not fall when what it crosses is gone. */
		bool bBatten = false;
		/** Plywood: how far this sheet is under the face one sees (cm), and its number from there. */
		double Under = 0.0;
		int32 Sheet = 0;
		/** Another sheet is behind this one. */
		bool bInner = false;

		FVector2d Across() const { return FVector2d(-Grain.Y, Grain.X); }
		FVector2d At(double A, double B) const { return Middle + Grain * A + Across() * B; }
		FPolygon2d Shape() const
		{
			return FPolygon2d(TArray<FVector2d>{ At(-Long + Slant[0], -Wide), At(Long + Slant[1], -Wide), At(Long - Slant[1], Wide), At(-Long - Slant[0], Wide) });
		}
	};

	/** Wood gives way along the grain: the hole of a bullet is longer than it is tall. */
	inline FPolygon2d Torn(const FBFWallHole& Hole, const FBoard& Board)
	{
		FPolygon2d Shape = Outline(Hole);
		const FVector2d Centre(Hole.Centre);
		TArray<FVector2d> Vertices;
		for (const FVector2d& V : Shape.GetVertices())
		{
			const FVector2d Q = V - Centre;
			Vertices.Add(Centre + Board.Grain * (Q.Dot(Board.Grain) * 1.45) + Board.Across() * (Q.Dot(Board.Across()) * 0.92));
		}
		return FPolygon2d(Vertices);
	}

	/** Where a blow snaps a board: how far along it from its middle, how much it takes on each side. False when it only grazes it. */
	inline bool SnapReach(const FBFWallHole& Hole, const FBoard& Board, double& Along, double& Half)
	{
		const FVector2d Q = FVector2d(Hole.Centre) - Board.Middle;
		Along = Q.Dot(Board.Grain);
		const double B = Q.Dot(Board.Across());
		const double Radius = Hole.Radius;
		const double Low = FMath::Max(-Board.Wide, B - Radius);
		const double High = FMath::Min(Board.Wide, B + Radius);
		if (High - Low < 0.45 * 2.0 * Board.Wide || FMath::Abs(Along) > Board.Long + Radius)
		{
			return false;
		}
		const double Off = FMath::Max(0.0, FMath::Abs(B) - 0.5 * Board.Wide);
		Half = FMath::Max(0.4 * Radius, FMath::Sqrt(FMath::Max(0.0, Radius * Radius - Off * Off)));
		return true;
	}

	/**
	 * A blow or a charge does not cut a round hole in a board: it snaps it. Wood parts along its fibres, so the end that
	 * stays is a stair of strips with straight sides, a few of them long and pointed; in plywood each sheet ends elsewhere.
	 * Over: how far the cut goes past the two long edges.
	 */
	inline bool Snap(const FBFWallHole& Hole, const FBoard& Board, int32 Index, FPolygon2d& Out, double Over = 0.4)
	{
		double A = 0.0;
		double Half = 0.0;
		if (!SnapReach(Hole, Board, A, Half))
		{
			return false;
		}
		// the outer sheets tear away further than the heart of the board
		constexpr double Share[3] = { 1.10, 0.90, 1.02 };
		Half *= Share[FMath::Clamp(Board.Sheet, 0, 2)];
		FRandomStream Rand(static_cast<int32>(Hole.Seed) * 7919 + Index * 131 + Board.Sheet * 1709 + 5);
		const double Tall = 2.0 * (Board.Wide + Over);
		TArray<FVector2d> Vertices;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			// up along the right end of the hole, down along the left one
			const double Way = Side == 0 ? 1.0 : -1.0;
			const double Aslant = Rand.FRandRange(-0.30f, 0.30f) * Half; // no break is square to its board
			double Walk = 0.0;
			double Run = 0.0;
			while (Run < Tall - 0.01)
			{
				double Strip = FMath::Lerp(0.30, 2.3, FMath::Square(static_cast<double>(Rand.FRand())));
				if (Tall - Run - Strip < 0.3)
				{
					Strip = Tall - Run;
				}
				Walk = FMath::Clamp(Walk + Rand.FRandRange(-0.11f, 0.11f) * Half, -0.16 * Half, 0.16 * Half);
				const double Foot = Half + Walk + Aslant * (2.0 * Run / Tall - 1.0);
				auto Add = [&](double Reach, double Up)
				{
					Vertices.Add(Board.At(A + Way * FMath::Max(0.14 * Half, Reach), Way * (-0.5 * Tall + Up)));
				};
				const float Luck = Rand.FRand();
				if (Luck < 0.20f && Strip > 0.45)
				{
					// a splinter: wide where it is still held, a point where it has parted
					const double Reach = Rand.FRandRange(0.22f, 0.72f) * Half;
					const double Tip = Rand.FRandRange(0.15f, 0.85f);
					Add(Foot, Run);
					Add(Foot - Reach * 0.55, Run + Strip * Tip * 0.62);
					Add(Foot - Reach, Run + Strip * Tip);
					Add(Foot - Reach * 0.42, Run + Strip * (Tip + (1.0 - Tip) * 0.42));
					Add(Foot, Run + Strip);
				}
				else
				{
					// a strip, its end a little aslant; now and then one that has come away further back
					const double Back = Luck > 0.90f ? Rand.FRandRange(0.12f, 0.42f) * Half : Rand.FRandRange(-0.05f, 0.05f) * Half;
					const double Lean = Rand.FRandRange(-0.35f, 0.35f) * FMath::Min(Strip, 1.4);
					Add(Foot + Back - Lean, Run);
					Add(Foot + Back + Lean, Run + Strip);
				}
				Run += Strip;
			}
		}
		Out = FPolygon2d(Vertices);
		return true;
	}

	/** Fibres that stay on the broken ends, bent out of the board: thin pieces that end in a point. */
	inline void WriteSplinters(FWriter& Out, const FBoard& Board, const FBFWallHole& Hole, int32 Index, const TArray<FBFWallHole>& Holes, double HalfWidth, int32 Material)
	{
		double A = 0.0;
		double Half = 0.0;
		if (!SnapReach(Hole, Board, A, Half))
		{
			return;
		}
		FRandomStream Rand(static_cast<int32>(Hole.Seed) * 5171 + Index * 257 + 3);
		const double Thick = Board.FrontX - Board.BackX;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const double Way = Side == 0 ? 1.0 : -1.0;
			const int32 Count = FMath::RoundToInt32(Board.Wide * Rand.FRandRange(0.55f, 0.95f));
			for (int32 k = 0; k < Count; ++k)
			{
				const double Up = Rand.FRandRange(-0.94f, 0.94f) * Board.Wide;
				const double Root = A + Way * (Half * 1.08 + 1.2);
				if (FMath::Abs(Root) > Board.Long - 1.0)
				{
					continue;
				}
				const FVector2d P = Board.At(Root, Up);
				if (Holes.ContainsByPredicate([&P](const FBFWallHole& Other) { return Other.Radius >= 6.f && (FVector2d(Other.Centre) - P).Length() < Other.Radius * 0.98; }))
				{
					continue; // another blow has taken what would hold it
				}
				const double Long = FMath::Lerp(2.4, 0.95 * Half, FMath::Square(static_cast<double>(Rand.FRand()))) + 1.2;
				const double Wide = Rand.FRandRange(0.16f, 0.62f);
				const double Deep = Rand.FRandRange(0.09f, 0.30f);
				const double X0 = Board.BackX + Thick * Rand.FRandRange(0.12f, 0.88f);
				const double Bend = Rand.FRandRange(-0.42f, 0.42f) * Long * (Rand.FRand() < 0.3f ? 1.0 : 0.35);
				const double Stray = Rand.FRandRange(-0.12f, 0.12f) * Long;
				// three rings of four corners: the root, the belly, the point
				FVector3d Ring[3][4];
				constexpr double At[3] = { 0.0, 0.55, 1.0 };
				constexpr double Size[3] = { 1.0, 0.72, 0.10 };
				for (int32 r = 0; r < 3; ++r)
				{
					const double T = At[r];
					const FVector2d C = Board.At(Root - Way * Long * T, Up + Stray * T * T);
					const FVector2d Side2 = Board.Across() * (Wide * Size[r]);
					const double X = X0 + Bend * T * T;
					const double D = Deep * Size[r];
					Ring[r][0] = FVector3d(X - D, C.X - Side2.X - HalfWidth, C.Y - Side2.Y);
					Ring[r][1] = FVector3d(X + D, C.X - Side2.X * 0.8 - HalfWidth, C.Y - Side2.Y * 0.8);
					Ring[r][2] = FVector3d(X + D, C.X + Side2.X - HalfWidth, C.Y + Side2.Y);
					Ring[r][3] = FVector3d(X - D, C.X + Side2.X * 0.8 - HalfWidth, C.Y + Side2.Y * 0.8);
				}
				const FVector4f Tone(1.f, 1.f, 0.55f + 0.3f * Rand.FRand(), 1.f);
				const float Start = Rand.FRandRange(0.f, 5.f);
				for (int32 r = 0; r < 2; ++r)
				{
					const FVector3d Heart = (Ring[r][0] + Ring[r][2] + Ring[r + 1][0] + Ring[r + 1][2]) * 0.25;
					for (int32 c = 0; c < 4; ++c)
					{
						const int32 d = (c + 1) % 4;
						const FVector3d Middle = (Ring[r][c] + Ring[r][d] + Ring[r + 1][c] + Ring[r + 1][d]) * 0.25;
						const FVector3d Facing = (Middle - Heart).GetSafeNormal();
						const float U0 = Start + static_cast<float>(At[r] * Long / 100.0);
						const float U1 = Start + static_cast<float>(At[r + 1] * Long / 100.0);
						const float V0 = 0.003f * c;
						const int32 I0 = Out.Vertex(Ring[r][c], FVector3f(Facing), FVector2f(U0, V0), Tone);
						const int32 I1 = Out.Vertex(Ring[r][d], FVector3f(Facing), FVector2f(U0, V0 + 0.003f), Tone);
						const int32 I2 = Out.Vertex(Ring[r + 1][d], FVector3f(Facing), FVector2f(U1, V0 + 0.003f), Tone);
						const int32 I3 = Out.Vertex(Ring[r + 1][c], FVector3f(Facing), FVector2f(U1, V0), Tone);
						Out.Triangle(I0, I1, I2, Facing, Material);
						Out.Triangle(I0, I2, I3, Facing, Material);
					}
				}
			}
		}
	}

	/** One board minus its holes: cut edges that catch the light, pale wood where it has broken, nothing left hanging in the air. Returns its area. */
	inline double WriteBoard(FWriter& Out, const FBoard& Board, const TArray<FGeneralPolygon2d>& Cuts, const TArray<FAxisAlignedBox2d>& Supports, double HalfWidth, int32 BrokenMaterial)
	{
		const double Bevel = Board.Sheet == 0 ? 0.14 : 0.03;
		constexpr double Ripped = 0.12; // where it has snapped the edge is raw: the sheets under it show instead
		const FPolygon2d Shape = Board.Shape();
		const FGeneralPolygon2d Whole(Shape);
		TArray<FGeneralPolygon2d> Pieces;
		if (Cuts.IsEmpty() || !PolygonsDifference(MakeArrayView(&Whole, 1), Cuts, Pieces))
		{
			Pieces.Reset();
			Pieces.Add(Whole);
		}
		const double Sign = Board.FrontX > Board.BackX ? 1.0 : -1.0;
		const FVector3d Out3(Sign, 0.0, 0.0);
		const FVector3f OutNormal(Out3);
		const double RimX = Board.FrontX - Sign * Bevel;
		const double Deep = FMath::Abs(RimX - Board.BackX);
		const FVector4f Flat(1.f, 1.f, Board.Tone, 1.f);
		const FVector4f Rim(1.f, 0.f, Board.Tone, 1.f);
		const FVector4f Behind(0.72f, 1.f, Board.Tone, 1.f);
		auto Place = [HalfWidth](const FVector2d& P, double X) { return FVector3d(X, P.X - HalfWidth, P.Y); };
		auto Picture = [&Board](const FVector2d& P, double Extra)
		{
			const FVector2d Q = P - Board.Middle;
			return FVector2f(static_cast<float>(Q.Dot(Board.Grain) / 100.0), static_cast<float>((Q.Dot(Board.Across()) + Extra) / 100.0)) + Board.Picture;
		};
		auto Key = [](const FVector2d& P) { return FIntPoint(FMath::RoundToInt32(P.X * 200.0), FMath::RoundToInt32(P.Y * 200.0)); };
		auto IsSawn = [&Shape](const FVector2d& P)
		{
			const TArray<FVector2d>& V = Shape.GetVertices();
			for (int32 i = 0; i < V.Num(); ++i)
			{
				const FVector2d A = V[i];
				const FVector2d D = V[(i + 1) % V.Num()] - A;
				const double T = FMath::Clamp((P - A).Dot(D) / FMath::Max(D.SquaredLength(), 1e-6), 0.0, 1.0);
				if ((A + D * T - P).SquaredLength() < 0.0025)
				{
					return true;
				}
			}
			return false;
		};

		double Area = 0.0;
		for (const FGeneralPolygon2d& Piece : Pieces)
		{
			const FAxisAlignedBox2d Bounds = Piece.Bounds();
			const double Size = FMath::Abs(Piece.SignedArea());
			if (Size < 3.0 || (Supports.Num() > 0 && !Supports.ContainsByPredicate([&Bounds](const FAxisAlignedBox2d& Support) { return Support.Intersects(Bounds); })))
			{
				continue;
			}
			Area += Size;

			// the way each side looks, and each corner drawn back by the width of the bevel
			TMap<FIntPoint, FVector2d> Shy;
			auto Away = [](const FVector2d& A, const FVector2d& B, bool bSolidLeft)
			{
				const FVector2d D = (B - A) / FMath::Max((B - A).Length(), 1e-6);
				return bSolidLeft ? FVector2d(D.Y, -D.X) : FVector2d(-D.Y, D.X);
			};
			auto DrawBack = [&](const FPolygon2d& Loop, bool bHole)
			{
				const TArray<FVector2d>& V = Loop.GetVertices();
				const bool bSolidLeft = (Loop.SignedArea() > 0.0) != bHole;
				for (int32 i = 0; i < V.Num(); ++i)
				{
					const FVector2d N0 = Away(V[(i + V.Num() - 1) % V.Num()], V[i], bSolidLeft);
					const FVector2d N1 = Away(V[i], V[(i + 1) % V.Num()], bSolidLeft);
					const FVector2d Before = (V[(i + V.Num() - 1) % V.Num()] + V[i]) * 0.5;
					const FVector2d After = (V[(i + 1) % V.Num()] + V[i]) * 0.5;
					const double Width = IsSawn(Before) || IsSawn(After) ? Bevel : Ripped;
					Shy.Add(Key(V[i]), V[i] - (N0 + N1) * (Width / FMath::Max(0.55, 1.0 + N0.Dot(N1))));
				}
			};
			DrawBack(Piece.GetOuter(), false);
			for (const FPolygon2d& Hole : Piece.GetHoles())
			{
				DrawBack(Hole, true);
			}

			TArray<FVector2d> Points;
			const TArray<FIndex3i> Triangles = ConstrainedDelaunayTriangulateWithVertices(Piece, Points);
			TArray<int32> Front;
			TArray<int32> Back;
			for (const FVector2d& P : Points)
			{
				const FVector2d* Drawn = Shy.Find(Key(P));
				const FVector2d Q = Drawn ? *Drawn : P;
				Front.Add(Out.Vertex(Place(Q, Board.FrontX), OutNormal, Picture(Q, 0.0), Flat));
				Back.Add(Out.Vertex(Place(P, Board.BackX), -OutNormal, Picture(P, 37.0), Behind));
			}
			for (const FIndex3i& T : Triangles)
			{
				if (Points.IsValidIndex(T.A) && Points.IsValidIndex(T.B) && Points.IsValidIndex(T.C))
				{
					Out.Triangle(Front[T.A], Front[T.B], Front[T.C], Out3, Board.Sheet == 0 ? Board.Material : BrokenMaterial);
					Out.Triangle(Back[T.A], Back[T.B], Back[T.C], -Out3, Board.bInner ? BrokenMaterial : Board.Material);
				}
			}

			auto Edge = [&](const FPolygon2d& Loop, bool bHole)
			{
				const TArray<FVector2d>& V = Loop.GetVertices();
				const bool bSolidLeft = (Loop.SignedArea() > 0.0) != bHole;
				double Run = 0.0;
				for (int32 i = 0; i < V.Num(); ++i)
				{
					const FVector2d A = V[i];
					const FVector2d B = V[(i + 1) % V.Num()];
					if ((B - A).Length() < 0.01)
					{
						continue;
					}
					const FVector2d N = Away(A, B, bSolidLeft);
					const bool bSawn = IsSawn((A + B) * 0.5);
					const int32 Material = BrokenMaterial; // sawn or snapped, the sheets are there
					const FVector3d Facing(0.0, N.X, N.Y);
					const FVector3d Half = (Facing + Out3).GetSafeNormal();
					const FVector2d* A1 = Shy.Find(Key(A));
					const FVector2d* B1 = Shy.Find(Key(B));
					const FVector4f& Tone = bSawn ? Rim : Flat;
					// on its edge plywood shows its sheets, one over the other from the face to the back
					const float Along0 = static_cast<float>(Run / 100.0) + Board.Picture.X;
					const float Along1 = static_cast<float>((Run + (B - A).Length()) / 100.0) + Board.Picture.X;
					Run += (B - A).Length();
					auto Sheets = [&Board, Along0, Along1](bool bSecond, double Depth) { return FVector2f(bSecond ? Along1 : Along0, static_cast<float>((Board.Under + Depth) / 100.0)); };
					if (A1 && B1)
					{
						const int32 I0 = Out.Vertex(Place(*A1, Board.FrontX), FVector3f(Half), bSawn && Board.Sheet == 0 ? Picture(*A1, 0.0) : Sheets(false, 0.0), Tone);
						const int32 I1 = Out.Vertex(Place(*B1, Board.FrontX), FVector3f(Half), bSawn && Board.Sheet == 0 ? Picture(*B1, 0.0) : Sheets(true, 0.0), Tone);
						const int32 I2 = Out.Vertex(Place(B, RimX), FVector3f(Half), bSawn && Board.Sheet == 0 ? Picture(B, 0.0) : Sheets(true, Bevel), Tone);
						const int32 I3 = Out.Vertex(Place(A, RimX), FVector3f(Half), bSawn && Board.Sheet == 0 ? Picture(A, 0.0) : Sheets(false, Bevel), Tone);
						Out.Triangle(I0, I1, I2, Half, Material);
						Out.Triangle(I0, I2, I3, Half, Material);
					}
					const int32 I0 = Out.Vertex(Place(A, RimX), FVector3f(Facing), Sheets(false, Bevel), Flat);
					const int32 I1 = Out.Vertex(Place(B, RimX), FVector3f(Facing), Sheets(true, Bevel), Flat);
					const int32 I2 = Out.Vertex(Place(B, Board.BackX), FVector3f(Facing), Sheets(true, Bevel + Deep), Flat);
					const int32 I3 = Out.Vertex(Place(A, Board.BackX), FVector3f(Facing), Sheets(false, Bevel + Deep), Flat);
					Out.Triangle(I0, I1, I2, Facing, Material);
					Out.Triangle(I0, I2, I3, Facing, Material);
				}
			};
			Edge(Piece.GetOuter(), false);
			for (const FPolygon2d& Hole : Piece.GetHoles())
			{
				Edge(Hole, true);
			}
		}
		return Area;
	}

	/** Under the boards of a door a drone can still go. */
	constexpr double DroneGap = 24.0;

	/**
	 * A barricade: first the two uprights on the frame, then the planks of plywood from the bottom up, cut to size and
	 * clamped at both ends. The same on every machine.
	 */
	inline TArray<FBoard> BarricadeBoards(double Width, double Height, double Half, double Skin, bool bWindow, int32 Seed)
	{
		FRandomStream Rand(Seed);
		TArray<FBoard> Result;
		auto Look = [&Rand](FBoard& Board)
		{
			Board.Tone = Rand.FRandRange(0.25f, 0.75f);
			Board.Picture = FVector2f(Rand.FRandRange(0.f, 9.f), Rand.FRandRange(0.f, 9.f));
		};
		const double Foot = bWindow ? 0.0 : DroneGap;
		for (const double U : { 4.7, Width - 4.7 })
		{
			FBoard& Batten = Result.AddDefaulted_GetRef();
			Batten.Middle = FVector2d(U, Height * 0.5 + 0.2);
			Batten.Grain = FVector2d(0.0, 1.0);
			Batten.Long = Height * 0.5 - 1.0;
			Batten.Wide = 4.3;
			Batten.FrontX = -Half;
			Batten.BackX = -Half + Skin;
			Batten.Material = 1;
			Batten.Skin = 1;
			Batten.bBatten = true;
			Look(Batten);
		}
		const int32 Count = FMath::Max(1, FMath::RoundToInt32((Height - Foot) / (Plank + PlankGap)));
		TArray<double> Share;
		double Whole = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Share.Add(Rand.FRandRange(0.97f, 1.03f));
			Whole += Share.Last();
		}
		double Low = Foot;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Row = (Height - Foot) * Share[Index] / Whole;
			FBoard& Board = Result.AddDefaulted_GetRef();
			const double Left = Rand.FRandRange(0.2f, 0.6f);
			const double Right = Rand.FRandRange(0.2f, 0.6f);
			Board.Middle = FVector2d(0.5 * (Left + Width - Right), Low + 0.5 * Row);
			Board.Long = 0.5 * (Width - Left - Right);
			Board.Wide = 0.5 * (Row - Rand.FRandRange(0.45f, 0.70f));
			const double Lean = Rand.FRandRange(-1.f, 1.f) * 0.14 / FMath::Max(Board.Long, 20.0);
			Board.Grain = FVector2d(FMath::Cos(Lean), FMath::Sin(Lean));
			Board.FrontX = Half + Rand.FRandRange(-0.10f, 0.16f);
			Board.BackX = Half - Skin;
			Board.Material = 0;
			Look(Board);
			Low += Row;
		}
		return Result;
	}

	/** The boards of a hatch: the floor of whoever is above runs along it, the ones under it across. */
	inline TArray<FBoard> HatchBoards(double Width, double Height, double Half, double Skin, int32 Seed)
	{
		FRandomStream Rand(Seed);
		TArray<FBoard> Result;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const double Across = Side == 0 ? Width : Height;
			const int32 Count = FMath::Max(1, FMath::RoundToInt32(Across / (Side == 0 ? FloorBoard : 27.5)));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FBoard& Board = Result.AddDefaulted_GetRef();
				const double At = Across * (Index + 0.5) / Count;
				Board.Middle = Side == 0 ? FVector2d(At, Height * 0.5) : FVector2d(Width * 0.5, At);
				Board.Grain = Side == 0 ? FVector2d(0.0, 1.0) : FVector2d(1.0, 0.0);
				Board.Long = 0.5 * (Side == 0 ? Height : Width) - 0.1;
				Board.Wide = 0.5 * Across / Count - 0.11;
				Board.FrontX = Side == 0 ? Half : -Half;
				Board.BackX = Side == 0 ? Half - Skin : -Half + Skin;
				Board.Material = Side;
				Board.Skin = static_cast<uint8>(Side);
				Board.Tone = Rand.FRandRange(0.1f, 0.9f);
				Board.Picture = FVector2f(Rand.FRandRange(0.f, 9.f), Rand.FRandRange(0.f, 9.f));
			}
		}
		return Result;
	}
}
