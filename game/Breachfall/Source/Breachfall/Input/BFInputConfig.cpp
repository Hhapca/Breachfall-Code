#include "Input/BFInputConfig.h"

#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "UObject/Package.h"

namespace BFInput
{
	static UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, FName(Name));
		Action->ValueType = Type;
		return Action;
	}

	static void AddSwizzle(UObject* Outer, FEnhancedActionKeyMapping& Mapping)
	{
		UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Outer);
		Swizzle->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Swizzle);
	}

	static void AddNegate(UObject* Outer, FEnhancedActionKeyMapping& Mapping, bool bX, bool bY)
	{
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(Outer);
		Negate->bX = bX;
		Negate->bY = bY;
		Negate->bZ = false;
		Mapping.Modifiers.Add(Negate);
	}

	/** W A S D as a vector: X to the right, Y forward. */
	static void MapMove(UInputMappingContext* Ctx, UInputAction* Action)
	{
		AddSwizzle(Ctx, Ctx->MapKey(Action, EKeys::W));
		{
			FEnhancedActionKeyMapping& M = Ctx->MapKey(Action, EKeys::S);
			AddSwizzle(Ctx, M);
			AddNegate(Ctx, M, false, true);
		}
		Ctx->MapKey(Action, EKeys::D);
		AddNegate(Ctx, Ctx->MapKey(Action, EKeys::A), true, false);
	}

	/** The mouse; Y inverted so that moving it up looks up. */
	static void MapLook(UInputMappingContext* Ctx, UInputAction* Action)
	{
		AddNegate(Ctx, Ctx->MapKey(Action, EKeys::Mouse2D), false, true);
	}
}

UBFInputConfig* UBFInputConfig::Create(UObject* Outer)
{
	using namespace BFInput;

	UBFInputConfig* Config = NewObject<UBFInputConfig>(Outer ? Outer : GetTransientPackage());

	Config->Move = MakeAction(Config, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	Config->Look = MakeAction(Config, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	Config->Jump = MakeAction(Config, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	Config->Sprint = MakeAction(Config, TEXT("IA_Sprint"), EInputActionValueType::Boolean);
	Config->SlowWalk = MakeAction(Config, TEXT("IA_SlowWalk"), EInputActionValueType::Boolean);
	Config->Crouch = MakeAction(Config, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	Config->LeanLeft = MakeAction(Config, TEXT("IA_LeanLeft"), EInputActionValueType::Boolean);
	Config->LeanRight = MakeAction(Config, TEXT("IA_LeanRight"), EInputActionValueType::Boolean);
	Config->Aim = MakeAction(Config, TEXT("IA_Aim"), EInputActionValueType::Boolean);
	Config->Prone = MakeAction(Config, TEXT("IA_Prone"), EInputActionValueType::Boolean);
	Config->Interact = MakeAction(Config, TEXT("IA_Interact"), EInputActionValueType::Boolean);
	Config->Melee = MakeAction(Config, TEXT("IA_Melee"), EInputActionValueType::Boolean);
	Config->Fire = MakeAction(Config, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	Config->Reload = MakeAction(Config, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	Config->Primary = MakeAction(Config, TEXT("IA_Primary"), EInputActionValueType::Boolean);
	Config->Sidearm = MakeAction(Config, TEXT("IA_Sidearm"), EInputActionValueType::Boolean);
	Config->OtherWeapon = MakeAction(Config, TEXT("IA_OtherWeapon"), EInputActionValueType::Boolean);
	Config->Devices = MakeAction(Config, TEXT("IA_Devices"), EInputActionValueType::Boolean);
	Config->ThrowDrone = MakeAction(Config, TEXT("IA_ThrowDrone"), EInputActionValueType::Boolean);
	Config->Confirm = MakeAction(Config, TEXT("IA_Confirm"), EInputActionValueType::Boolean);
	Config->Ping = MakeAction(Config, TEXT("IA_Ping"), EInputActionValueType::Boolean);
	Config->Wheel = MakeAction(Config, TEXT("IA_Wheel"), EInputActionValueType::Boolean);
	Config->DevicePage = MakeAction(Config, TEXT("IA_DevicePage"), EInputActionValueType::Boolean);
	Config->DeviceMove = MakeAction(Config, TEXT("IA_DeviceMove"), EInputActionValueType::Axis2D);
	Config->DeviceLook = MakeAction(Config, TEXT("IA_DeviceLook"), EInputActionValueType::Axis2D);
	Config->DeviceJump = MakeAction(Config, TEXT("IA_DeviceJump"), EInputActionValueType::Boolean);
	Config->DeviceBoost = MakeAction(Config, TEXT("IA_DeviceBoost"), EInputActionValueType::Boolean);
	Config->DeviceScan = MakeAction(Config, TEXT("IA_DeviceScan"), EInputActionValueType::Boolean);
	Config->DevicePrevious = MakeAction(Config, TEXT("IA_DevicePrevious"), EInputActionValueType::Boolean);
	Config->DeviceNext = MakeAction(Config, TEXT("IA_DeviceNext"), EInputActionValueType::Boolean);
	Config->DeviceClose = MakeAction(Config, TEXT("IA_DeviceClose"), EInputActionValueType::Boolean);
	Config->Pause = MakeAction(Config, TEXT("IA_Pause"), EInputActionValueType::Boolean);
	Config->Pause->bTriggerWhenPaused = true;

	UInputMappingContext* Ctx = NewObject<UInputMappingContext>(Config, TEXT("IMC_Default"));
	Config->Context = Ctx;

	MapMove(Ctx, Config->Move);
	MapLook(Ctx, Config->Look);
	Ctx->MapKey(Config->Jump, EKeys::SpaceBar);
	Ctx->MapKey(Config->Sprint, EKeys::LeftShift);
	Ctx->MapKey(Config->SlowWalk, EKeys::LeftAlt);
	Ctx->MapKey(Config->Crouch, EKeys::C);
	Ctx->MapKey(Config->Crouch, EKeys::LeftControl);
	Ctx->MapKey(Config->LeanLeft, EKeys::Q);
	Ctx->MapKey(Config->LeanRight, EKeys::E);
	Ctx->MapKey(Config->Aim, EKeys::RightMouseButton);
	Ctx->MapKey(Config->Prone, EKeys::Z);
	Ctx->MapKey(Config->Interact, EKeys::F);
	Ctx->MapKey(Config->Melee, EKeys::V);
	Ctx->MapKey(Config->Fire, EKeys::LeftMouseButton);
	Ctx->MapKey(Config->Reload, EKeys::R);
	Ctx->MapKey(Config->Primary, EKeys::One);
	Ctx->MapKey(Config->Sidearm, EKeys::Two);
	Ctx->MapKey(Config->OtherWeapon, EKeys::MouseScrollUp);
	Ctx->MapKey(Config->OtherWeapon, EKeys::MouseScrollDown);
	Ctx->MapKey(Config->Devices, EKeys::Five);
	Ctx->MapKey(Config->ThrowDrone, EKeys::Six);
	Ctx->MapKey(Config->Ping, EKeys::MiddleMouseButton);
	Ctx->MapKey(Config->Wheel, EKeys::T);
	Ctx->MapKey(Config->Confirm, EKeys::Enter);
	Ctx->MapKey(Config->Pause, EKeys::Escape);
	Ctx->MapKey(Config->Pause, EKeys::P);

	UInputMappingContext* Device = NewObject<UInputMappingContext>(Config, TEXT("IMC_Device"));
	Config->DeviceContext = Device;
	MapMove(Device, Config->DeviceMove);
	MapLook(Device, Config->DeviceLook);
	Device->MapKey(Config->DeviceJump, EKeys::SpaceBar);
	Device->MapKey(Config->DeviceBoost, EKeys::LeftShift);
	Device->MapKey(Config->DeviceScan, EKeys::LeftMouseButton);
	Device->MapKey(Config->DevicePrevious, EKeys::Q);
	Device->MapKey(Config->DeviceNext, EKeys::E);
	Device->MapKey(Config->DeviceClose, EKeys::Five);
	Device->MapKey(Config->Ping, EKeys::MiddleMouseButton);
	Device->MapKey(Config->Wheel, EKeys::T);
	Device->MapKey(Config->DevicePage, EKeys::MouseScrollUp);
	Device->MapKey(Config->DevicePage, EKeys::MouseScrollDown);
	Device->MapKey(Config->Confirm, EKeys::Enter);
	Device->MapKey(Config->Pause, EKeys::Escape);
	Device->MapKey(Config->Pause, EKeys::P);

	return Config;
}
