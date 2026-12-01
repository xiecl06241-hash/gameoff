#include "ShiftStoreGameMode.h"
#include "ShiftLocalization.h"
#include "ShiftPlayerCharacter.h"
#include "ShiftPlayerController.h"
#include "ShiftGuideActor.h"
#include "ShiftFeedbackTest.h"
#include "ShiftHUD.h"
#include "ShiftDirector.h"
#include "ShiftTaskTarget.h"
#include "ShiftCustomer.h"
#include "ShiftItem.h"
#include "ShiftClueActor.h"
#include "ShiftResidentActor.h"
#include "ShiftSaveGame.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/TextRenderComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "Misc/FileHelper.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "GameFramework/PlayerController.h"

const FString AShiftStoreGameMode::PlayerSaveSlotName(TEXT("ShiftStoreSlot"));

namespace
{
struct FCachedPcm
{
	int64 FileSize = 0;
	int32 Rate = 0;
	int32 Channels = 0;
	TArray<uint8> Pcm;
};

USoundWaveProcedural* LoadPcmCue(UObject* Outer, const FString& FileName)
{
	if (FPaths::GetCleanFilename(FileName) != FileName || !FileName.EndsWith(TEXT(".wav"))) { return nullptr; }
	const FString Path = FPaths::ProjectContentDir() / TEXT("Localization/Audio") / FileName;
	const int64 FileSize = IFileManager::Get().FileSize(*Path);
	if (FileSize < 12 || FileSize > 64 * 1024 * 1024) { return nullptr; }
	static TMap<FString, FCachedPcm> Cache;
	if (const FCachedPcm* Hit = Cache.Find(FileName); Hit && Hit->FileSize == FileSize)
	{
		USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(Outer);
		Wave->SetSampleRate(Hit->Rate);
		Wave->NumChannels = Hit->Channels;
		Wave->Duration = float(Hit->Pcm.Num()) / (Hit->Rate * Hit->Channels * 2);
		Wave->QueueAudio(Hit->Pcm.GetData(), Hit->Pcm.Num());
		return Wave;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() < 12 || Bytes.Num() > 64 * 1024 * 1024) { return nullptr; }
	const auto Read16 = [&Bytes](int32 At) { return uint16(Bytes[At]) | (uint16(Bytes[At + 1]) << 8); };
	const auto Read32 = [&Bytes](int32 At) { return uint32(Bytes[At]) | (uint32(Bytes[At + 1]) << 8) | (uint32(Bytes[At + 2]) << 16) | (uint32(Bytes[At + 3]) << 24); };
	if (FMemory::Memcmp(Bytes.GetData(), "RIFF", 4) || FMemory::Memcmp(Bytes.GetData() + 8, "WAVE", 4)) { return nullptr; }
	const int64 End = int64(Read32(4)) + 8;
	if (End < 12 || End > Bytes.Num()) { return nullptr; }
	int32 Channels = 0, Rate = 0, BlockAlign = 0;
	int32 DataOffset = 0, DataSize = 0;
	for (int64 Cursor = 12; Cursor < End;)
	{
		if (Cursor + 8 > End) { return nullptr; }
		const int32 At = static_cast<int32>(Cursor);
		const uint32 Size = Read32(At + 4);
		const int64 Next = Cursor + 8 + Size;
		if (Next + (Size & 1) > End) { return nullptr; }
		if (!FMemory::Memcmp(Bytes.GetData() + At, "fmt ", 4))
		{
			if (Size < 16 || Read16(At + 8) != 1 || Read16(At + 22) != 16) { return nullptr; }
			Channels = Read16(At + 10);
			const uint32 SampleRate = Read32(At + 12);
			if ((Channels != 1 && Channels != 2) || SampleRate < 8000 || SampleRate > 192000) { return nullptr; }
			Rate = static_cast<int32>(SampleRate);
			BlockAlign = Read16(At + 20);
			if (BlockAlign != Channels * 2 || Read32(At + 16) != uint32(Rate * BlockAlign)) { return nullptr; }
		}
		else if (!FMemory::Memcmp(Bytes.GetData() + At, "data", 4))
		{
			DataOffset = At + 8;
			DataSize = static_cast<int32>(Size);
		}
		Cursor = Next + (Size & 1);
	}
	if (!Rate || !DataSize || DataSize % BlockAlign) { return nullptr; }
	FCachedPcm Entry;
	Entry.FileSize = FileSize;
	Entry.Rate = Rate;
	Entry.Channels = Channels;
	Entry.Pcm.Append(Bytes.GetData() + DataOffset, DataSize);
	Cache.Add(FileName, MoveTemp(Entry));
	const FCachedPcm& Stored = Cache[FileName];
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(Outer);
	Wave->SetSampleRate(Stored.Rate);
	Wave->NumChannels = Stored.Channels;
	Wave->Duration = float(Stored.Pcm.Num()) / (Stored.Rate * BlockAlign);
	Wave->QueueAudio(Stored.Pcm.GetData(), Stored.Pcm.Num());
	return Wave;
}
}

void AShiftStoreGameMode::PlayOneShotWave(USoundWaveProcedural* Wave, float DurationSec, float Volume, const FVector* OptionalWorldLocation)
{
	if (!Wave) { return; }
	// Cap concurrent procedural one-shots so UE5's 32-channel AudioMixer can NEVER starve and go silent!
	while (ActiveOneShotAudio.Num() >= 14)
	{
		FOneShotAudioSlot Oldest = ActiveOneShotAudio[0];
		ActiveOneShotAudio.RemoveAt(0);
		if (UAudioComponent* C = Oldest.Comp.Get())
		{
			C->Stop();
			C->DestroyComponent();
		}
		if (USoundWaveProcedural* W = Oldest.Wave.Get())
		{
			RetainerWaves.Remove(W);
		}
	}

	UAudioComponent* Comp = OptionalWorldLocation
		? UGameplayStatics::SpawnSoundAtLocation(this, Wave, *OptionalWorldLocation, FRotator::ZeroRotator, Volume, 1.f, 0.f, nullptr, nullptr, true)
		: UGameplayStatics::SpawnSound2D(this, Wave, Volume, 1.f, 0.f, nullptr, false, true);
	if (Comp)
	{
		RetainerWaves.Add(Wave);
		ActiveOneShotAudio.Add({ Comp, Wave, FMath::Clamp(DurationSec + 0.14f, 0.18f, 6.0f) });
	}
}

void AShiftStoreGameMode::TickOneShotAudio(float DeltaSeconds)
{
	for (int32 i = ActiveOneShotAudio.Num() - 1; i >= 0; --i)
	{
		FOneShotAudioSlot& Slot = ActiveOneShotAudio[i];
		Slot.TimeLeft -= DeltaSeconds;
		UAudioComponent* Comp = Slot.Comp.Get();
		if (Slot.TimeLeft <= 0.f || !Comp || !Comp->IsPlaying())
		{
			if (Comp)
			{
				Comp->Stop();
				Comp->DestroyComponent();
			}
			if (USoundWaveProcedural* W = Slot.Wave.Get())
			{
				RetainerWaves.Remove(W);
			}
			ActiveOneShotAudio.RemoveAt(i);
		}
	}
}

bool AShiftStoreGameMode::PlayExternalOrSynthesizedCue(const FString& WavFileName, float FallbackFreqHz, float FallbackDurationSec, float Volume, bool bFallbackNoise, const FVector* OptionalWorldLocation)
{
	if (USoundWaveProcedural* Wave = LoadPcmCue(this, WavFileName))
	{
		PlayOneShotWave(Wave, Wave->Duration, Volume, OptionalWorldLocation);
		return true;
	}
	PlaySynthesizedCue(FallbackFreqHz, FallbackDurationSec, Volume, bFallbackNoise);
	return false;
}

AShiftStoreGameMode::AShiftStoreGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	DefaultPawnClass = AShiftPlayerCharacter::StaticClass();
	static ConstructorHelpers::FClassFinder<APawn> PlayerPawnBP(
		TEXT("/Game/ShiftStore/Blueprints/BP_ShiftPlayerCharacter"));
	if (PlayerPawnBP.Class)
	{
		DefaultPawnClass = PlayerPawnBP.Class;
	}

	PlayerControllerClass = AShiftPlayerController::StaticClass();
	HUDClass = AShiftHUD::StaticClass();
}

const FShiftNightSpec& AShiftStoreGameMode::CurrentNightSpec() const
{
	const TArray<FShiftNightSpec>& List = ShiftData::Nights();
	return List[FMath::Clamp(NightIndex, 0, List.Num() - 1)];
}

void AShiftStoreGameMode::BeginPlay()
{
	Super::BeginPlay();
	ShiftLoc::Initialize();
	SelectedLanguage = ShiftLoc::CurrentLanguage();
	FString PreviewLanguage;
	if (FParse::Value(FCommandLine::Get(), TEXT("ShiftLanguage="), PreviewLanguage))
	{
		for (int32 Index = 0; Index < ShiftLoc::LanguageCount; ++Index)
		{
			if (PreviewLanguage == ShiftLoc::LanguageCode(Index))
			{
				ShiftLoc::SetLanguage(Index, false);
				SelectedLanguage = Index;
				break;
			}
		}
	}

	Director = GetWorld()->SpawnActor<AShiftDirector>(FVector::ZeroVector, FRotator::ZeroRotator);
	GuideRenderer = GetWorld()->SpawnActor<AShiftGuideActor>(FVector::ZeroVector, FRotator::ZeroRotator);

	// Permanent warehouse stock carton dispenser
	AShiftTaskTarget* Source = GetWorld()->SpawnActor<AShiftTaskTarget>(FVector(400.f, 1380.f, 95.f), FRotator::ZeroRotator);
	if (Source)
	{
		Source->Setup(EShiftTaskType::CartonSource, TEXT("Take Stock Carton"), 0.f);
		CartonSource = Source;
	}

	// Permanent back-corridor emergency breaker for overriding a Store Shift
	if (AShiftTaskTarget* Breaker = GetWorld()->SpawnActor<AShiftTaskTarget>(ShiftData::BreakerLocation, FRotator::ZeroRotator))
	{
		Breaker->Setup(EShiftTaskType::BreakerBox, TEXT("Emergency Breaker"), 0.f);
		BreakerBoxTarget = Breaker;
	}

	SpawnStoryClues();
	SpawnResidents();
	SetupProceduralAudio();

	// If launched with -ShiftAutoStart or -ShiftSelfTest, jump straight into working state
	const FString CmdLine = FCommandLine::Get();
	bAutomatedSession = FParse::Param(*CmdLine, TEXT("ShiftSelfTest"))
		|| FParse::Param(*CmdLine, TEXT("ShiftLocalizationTest"))
		|| FParse::Param(*CmdLine, TEXT("ShiftFeedbackTest"))
		|| FParse::Param(*CmdLine, TEXT("ShiftPlaythroughTest"))
		|| FParse::Param(*CmdLine, TEXT("ShiftPauseTest"))
		|| FParse::Param(*CmdLine, TEXT("ShiftSensitivityTest"));
	if (FParse::Param(*CmdLine, TEXT("ShiftSelfTest")))
	{
		ShiftRunSelfTest();
		return;
	}
	if (FParse::Param(*CmdLine, TEXT("ShiftLocalizationTest")))
	{
		NightIndex = 0;
		OpenLanguageSelection();
		return;
	}
	bHasSavedProgress = LoadProgress();

	if (FParse::Param(*CmdLine, TEXT("ShiftAutoStart")))
	{
		StartNight(NightIndex);
		Phase = EShiftPhase::Working;
	}
	else
	{
		OpenLanguageSelection();
	}
	if (FParse::Param(*CmdLine, TEXT("ShiftFeedbackTest")) || FParse::Param(*CmdLine, TEXT("ShiftPlaythroughTest")))
	{
		GetWorld()->SpawnActor<AShiftFeedbackTest>();
	}
}

void AShiftStoreGameMode::OpenLanguageSelection()
{
	Phase = EShiftPhase::LanguageSelection;
	SelectedLanguage = ShiftLoc::CurrentLanguage();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetShowMouseCursor(true);
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
	}
}

void AShiftStoreGameMode::ConfirmLanguage()
{
	if (Phase != EShiftPhase::LanguageSelection || !ShiftLoc::SetLanguage(SelectedLanguage)) { return; }
	Phase = EShiftPhase::Title;
	if (AShiftPlayerController* PC = Cast<AShiftPlayerController>(GetWorld()->GetFirstPlayerController()))
	{
		if (PC->UsesUMG())
		{
			PC->SetShowMouseCursor(true);
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(Mode);
		}
		else
		{
			PC->SetShowMouseCursor(false);
			PC->SetInputMode(FInputModeGameOnly());
		}
	}
}

void AShiftStoreGameMode::SetupProceduralAudio()
{
	// Attach fridge hum to AudioAnchor_Refrigeration if present
	FVector FridgePos(350.f, 1000.f, 170.f);
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("Audio.Refrigeration")))
		{
			FridgePos = It->GetActorLocation();
			break;
		}
	}

	USoundWaveProcedural* HumWave = NewObject<USoundWaveProcedural>(this);
	HumWave->SetSampleRate(22050);
	HumWave->NumChannels = 1;
	HumWave->Duration = INDEFINITELY_LOOPING_DURATION;
	HumWave->SoundGroup = SOUNDGROUP_Effects;
	HumWave->bLooping = true;

	// Pre-fill 2 seconds of warm low-frequency refrigeration hum (60Hz + 120Hz harmonic)
	const int32 Samples = 22050 * 2;
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	for (int32 i = 0; i < Samples; ++i)
	{
		const float T = static_cast<float>(i) / 22050.f;
		const float Val = 0.55f * FMath::Sin(2.f * PI * 60.f * T) + 0.30f * FMath::Sin(2.f * PI * 120.f * T)
			+ 0.10f * FMath::Sin(2.f * PI * 180.f * T);
		Pcm[i] = static_cast<int16>(FMath::Clamp(Val * 2600.f, -32000.f, 32000.f));
	}
	HumWave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	FridgeHumComp = UGameplayStatics::SpawnSoundAtLocation(this, HumWave, FridgePos, FRotator::ZeroRotator, 0.45f, 1.f, 0.f);

	// Low hollow ancestral-hall wind drone for the Chinese-horror Otherworld (cross-fades with FridgeHumComp)
	USoundWaveProcedural* WindWave = NewObject<USoundWaveProcedural>(this);
	WindWave->SetSampleRate(22050);
	WindWave->NumChannels = 1;
	WindWave->Duration = INDEFINITELY_LOOPING_DURATION;
	WindWave->SoundGroup = SOUNDGROUP_Effects;
	WindWave->bLooping = true;
	TArray<int16> WindPcm;
	WindPcm.SetNumUninitialized(Samples);
	float SmoothNoise = 0.f;
	for (int32 i = 0; i < Samples; ++i)
	{
		const float T = static_cast<float>(i) / 22050.f;
		SmoothNoise = SmoothNoise * 0.96f + FMath::FRandRange(-1.f, 1.f) * 0.04f;
		const float Mod = 0.65f + 0.35f * FMath::Sin(2.f * PI * 0.35f * T);
		const float Drone = 0.45f * FMath::Sin(2.f * PI * 41.f * T) + 0.25f * FMath::Sin(2.f * PI * 61.5f * T) + SmoothNoise * 1.4f;
		WindPcm[i] = static_cast<int16>(FMath::Clamp(Drone * Mod * 4200.f, -32000.f, 32000.f));
	}
	WindWave->QueueAudio(reinterpret_cast<const uint8*>(WindPcm.GetData()), WindPcm.Num() * sizeof(int16));
	OtherworldAmbienceComp = UGameplayStatics::SpawnSound2D(this, WindWave, 0.001f);
}

void AShiftStoreGameMode::PlayFootstepCue(const FVector* OptionalWorldLocation, float Volume)
{
	if (bAutomatedSession) { return; }
	const int32 Index = FMath::RandRange(1, 6);
	const FString Name = FString::Printf(TEXT("footstep_%02d.wav"), Index);
	if (USoundWaveProcedural* Wave = LoadPcmCue(this, Name))
	{
		PlayOneShotWave(Wave, Wave->Duration, Volume, OptionalWorldLocation);
	}
}

void AShiftStoreGameMode::PlayHeartbeatCue(float Tension, bool bReverb)
{
	const float Vol = FMath::Lerp(0.24f, 0.58f, FMath::Clamp(Tension, 0.f, 1.f));
	const FString Wav = bReverb ? TEXT("heartbeat_reverb.wav") : (Tension > 0.65f ? TEXT("heartbeat_fast.wav") : TEXT("heartbeat.wav"));
	if (USoundWaveProcedural* Wave = LoadPcmCue(this, Wav))
	{
		PlayOneShotWave(Wave, Wave->Duration, Vol);
		return;
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(22050);
	Wave->NumChannels = 1;
	Wave->Duration = 0.28f;
	const int32 Samples = FMath::RoundToInt(22050.f * 0.28f);
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	for (int32 i = 0; i < Samples; ++i)
	{
		const float T = static_cast<float>(i) / 22050.f;
		// Lub-dub double thump envelope at t=0..0.09s and t=0.14..0.24s
		float Env = 0.f;
		if (T < 0.09f) { Env = FMath::Sin(PI * T / 0.09f); }
		else if (T >= 0.13f && T < 0.23f) { Env = 0.78f * FMath::Sin(PI * (T - 0.13f) / 0.10f); }
		const float Sig = 0.70f * FMath::Sin(2.f * PI * 54.f * T) + 0.30f * FMath::Sin(2.f * PI * 82.f * T);
		Pcm[i] = static_cast<int16>(FMath::Clamp(Sig * Env * Vol * 28000.f, -32000.f, 32000.f));
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	PlayOneShotWave(Wave, 0.28f, 1.f);
}

void AShiftStoreGameMode::PlayJumpscareStinger()
{
	if (bAutomatedSession) { return; }
	// Layered horror stinger: 60Hz sub-bass chest slam + dissonant metallic shriek + burst transient
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(22050);
	Wave->NumChannels = 1;
	const float Dur = 0.78f;
	Wave->Duration = Dur;
	const int32 Samples = FMath::RoundToInt(22050.f * Dur);
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	for (int32 i = 0; i < Samples; ++i)
	{
		const float T = static_cast<float>(i) / 22050.f;
		const float Env = (T < 0.015f) ? (T / 0.015f) : FMath::Exp(-(T - 0.015f) * 3.1f);
		const float SubSlam = 0.55f * FMath::Sin(2.f * PI * (62.f - T * 22.f) * T);
		const float Shriek = 0.28f * FMath::Sin(2.f * PI * (730.f + 160.f * FMath::Sin(T * 52.f)) * T)
			+ 0.24f * FMath::Sin(2.f * PI * 1118.f * T)
			+ 0.18f * FMath::Sin(2.f * PI * 1640.f * T);
		const float BurstNoise = (T < 0.16f ? 0.55f : 0.22f) * FMath::FRandRange(-1.f, 1.f);
		const float SampleVal = FMath::Clamp((SubSlam + Shriek + BurstNoise) * Env, -1.f, 1.f);
		Pcm[i] = static_cast<int16>(SampleVal * 31500.f);
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	PlayOneShotWave(Wave, Dur, 1.1f);
}

void AShiftStoreGameMode::BuildNightCustomerRoster()
{
	ActiveNightCustomers = CurrentNightSpec().Customers;
	if (bAutomatedSession || ActiveNightCustomers.IsEmpty()) { return; }

	// Night 1 hooks judges within the first 45 seconds: customer #2 is already a disguised entity!
	if (NightIndex == 0 && ActiveNightCustomers.Num() >= 2)
	{
		FShiftCustomerSpec& C2 = ActiveNightCustomers[1];
		C2.bAsksHelp = true;
		C2.bMonster = true;
		C2.Line = TEXT("Excuse me... where are the noodle cups?");
	}

	// Progressive rules: Night 1 uses 1 rule (HeadTilt), Night 2 uses 2, Night 3 uses all 3.
	TArray<EDisguiseTell> Tells;
	Tells.Add(EDisguiseTell::HeadTilt);
	if (ActiveRuleCount() >= 2) { Tells.Add(EDisguiseTell::RedGlare); }
	if (ActiveRuleCount() >= 3) { Tells.Add(EDisguiseTell::Floating); }
	for (int32 i = Tells.Num() - 1; i > 0; --i)
	{
		Tells.Swap(i, FMath::RandRange(0, i));
	}
	const TArray<FShiftProduct>& AllProducts = ShiftData::Products();
	int32 TellCursor = 0;
	for (FShiftCustomerSpec& C : ActiveNightCustomers)
	{
		if (C.bMonster)
		{
			C.Tell = Tells[TellCursor++ % Tells.Num()];
			// Randomize the post-reveal lost item SKU so players can never pre-stock a fixed counter item!
			if (!AllProducts.IsEmpty())
			{
				FName Picked = AllProducts[FMath::RandRange(0, AllProducts.Num() - 1)].Sku;
				if (Picked == C.WantedSku && AllProducts.Num() > 1)
				{
					Picked = AllProducts[(FMath::RandRange(1, AllProducts.Num() - 1)) % AllProducts.Num()].Sku;
				}
				C.MonsterSku = Picked;
			}
			else
			{
				C.MonsterSku = ShiftData::CounterSkuForTell(C.Tell);
			}
		}
	}

	// Shuffle arrival order on Night 2+ so repeat runs cannot memorize who is a monster; keep Night 1's fast hook pacing.
	if (NightIndex > 0)
	{
		for (int32 i = ActiveNightCustomers.Num() - 1; i > 1; --i)
		{
			ActiveNightCustomers.Swap(i, FMath::RandRange(1, i));
		}
	}
}

void AShiftStoreGameMode::PlayPositionalAnomalyPulse(const FVector& Location)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(22050);
	Wave->NumChannels = 1;
	Wave->Duration = 0.22f;
	const int32 Samples = FMath::RoundToInt(22050.f * 0.22f);
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	for (int32 i = 0; i < Samples; ++i)
	{
		const float T = static_cast<float>(i) / 22050.f;
		const float Env = FMath::Sin(PI * static_cast<float>(i) / Samples);
		const float Sig = 0.65f * FMath::Sin(2.f * PI * 210.f * T) + 0.35f * FMath::Sin(2.f * PI * 420.f * T);
		Pcm[i] = static_cast<int16>(FMath::Clamp(Sig * Env * 8500.f, -32000.f, 32000.f));
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	PlayOneShotWave(Wave, 0.22f, 0.55f, &Location);
}

void AShiftStoreGameMode::PlaySynthesizedCue(float FreqHz, float DurationSec, float Volume, bool bNoise)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(this);
	Wave->SetSampleRate(22050);
	Wave->NumChannels = 1;
	Wave->Duration = DurationSec;
	const int32 Samples = FMath::Max(256, FMath::RoundToInt(22050.f * DurationSec));
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(Samples);
	for (int32 i = 0; i < Samples; ++i)
	{
		const float T = static_cast<float>(i) / 22050.f;
		const float Env = FMath::Clamp(1.f - (static_cast<float>(i) / Samples), 0.f, 1.f);
		float Signal = FMath::Sin(2.f * PI * FreqHz * T);
		if (bNoise)
		{
			Signal = 0.5f * Signal + 0.5f * FMath::FRandRange(-1.f, 1.f);
		}
		Pcm[i] = static_cast<int16>(FMath::Clamp(Signal * Env * Volume * 24000.f, -32000.f, 32000.f));
	}
	Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	PlayOneShotWave(Wave, DurationSec, 1.f);
}

void AShiftStoreGameMode::ClearNightActors()
{
	for (TWeakObjectPtr<AShiftTaskTarget>& T : ActiveTasks)
	{
		if (AShiftTaskTarget* Ptr = T.Get()) { Ptr->Destroy(); }
	}
	ActiveTasks.Empty();
	if (AShiftCustomer* C = ActiveCustomer.Get()) { C->Destroy(); }
	ActiveCustomer.Reset();
	if (AShiftItem* L = ActiveLostItem.Get()) { L->Destroy(); }
	ActiveLostItem.Reset();
	// Merchandise left over from the previous night does not carry into the next one.
	for (TActorIterator<AShiftItem> It(GetWorld()); It; ++It)
	{
		if (It->Kind == EShiftItemKind::Product) { It->Destroy(); }
	}
}

int32 AShiftStoreGameMode::CountLooseMerchandise() const
{
	int32 Count = 0;
	for (TActorIterator<AShiftItem> It(GetWorld()); It; ++It)
	{
		if (It->Kind == EShiftItemKind::Product && !It->bLostItem && !It->bHotCup && !It->IsActorBeingDestroyed()) { ++Count; }
	}
	return Count;
}

bool AShiftStoreGameMode::TryFinishCleanup()
{
	if (Phase != EShiftPhase::Cleanup || !ActiveTasks.IsEmpty() || CountLooseMerchandise() > 0) { return false; }
	Phase = EShiftPhase::Dawn;
	SaveProgress();
	PlaySynthesizedCue(880.f, 0.35f, 0.30f);
	return true;
}

void AShiftStoreGameMode::StartNight(int32 InNightIndex)
{
	ResetDialogue();
	ClearNightActors();
	NightIndex = FMath::Clamp(InNightIndex, 0, ShiftData::Nights().Num() - 1);
	CheckpointNight = NightIndex;
	CheckpointWarded = TotalMonstersWarded;
	CheckpointShifts = TotalShiftsTriggered;
	CheckpointCluesMask = CollectedCluesMask;
	bCheckpointBrassKey = bHasBrassKey;
	bCheckpointPhoneAnswered = bOfficePhoneAnswered;
	CheckpointIncome = Income;
	CheckpointLosses = Losses;
	bHasNightCheckpoint = true;
	bOfficePhoneRinging = false;
	OfficePhoneTriggerTimer = (!bAutomatedSession && NightIndex >= 1 && !bOfficePhoneAnswered) ? 10.f : 0.f;
	OfficePhoneRingInterval = 0.f;
	CloseArchiveReader();
	NextCustomerIdx = 0;
	GuidedTaskIndex = 0;
	SalesSinceRestock = 0;
	ServiceTaskRotation = 0;
	CustomersServed = 0;
	Sanity = ShiftData::MaxSanity;
	CustomerSpawnCooldown = 1.5f;
	EerieFlickerTimer = (!bAutomatedSession && NightIndex == 0) ? 4.5f : 12.f;
	MicroShiftTimer = (!bAutomatedSession && NightIndex == 0) ? 2.5f : 14.f;
	MicroShiftRotation = 0;
	HeartbeatPulseAlpha = 0.f;
	HeartbeatTimer = 0.f;
	OtherworldStaySeconds = 0.f;
	OtherworldSanityDebt = 0.f;
	BuildNightCustomerRoster();

	if (Director)
	{
		Director->SetShifted(false);
		Director->ConfigureCrimeSceneForNight(NightIndex);
		Director->SetOfficePhoneRinging(false);
	}
	RefreshStoryClues();
	ResetResidentsForNight(NightIndex);

	if (AShiftPlayerCharacter* P = Cast<AShiftPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		P->ReleaseFromGrab(false);
		P->ConsumeHeldItem();
		P->Stamina = 100.f;
		P->bIsSprinting = false;
		P->SetActorLocationAndRotation(FVector(800.f, 150.f, 100.f), FRotator(0.f, 90.f, 0.f));
		if (AController* C = P->GetController()) { C->SetControlRotation(FRotator(0.f, 90.f, 0.f)); }
	}

	// Re-show any hidden mop/broom props so they can be picked up again
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("Tool.Mop")) || It->ActorHasTag(TEXT("Tool.Broom")))
		{
			It->SetActorHiddenInGame(false);
			It->SetActorEnableCollision(true);
		}
	}

	const FShiftNightSpec& Spec = CurrentNightSpec();
	if (!bAutomatedSession && NightIndex == 0)
	{
		// Single quick chore right in front of the player so the first customer & anomaly arrive within 15 seconds.
		SpawnTaskFromSpot(5);
	}
	else
	{
		for (int32 SpotIdx : Spec.OpeningTasks)
		{
			SpawnTaskFromSpot(SpotIdx);
		}
	}
	Phase = EShiftPhase::NightIntro;
	bRuleNoteOpen = false;
	RuleNoteAutoHideTimer = 0.f;
	RuleNoteRaiseAlpha = 0.f;
	bShowPhaseShiftPrompt = false;
	PhaseShiftPromptTimer = 0.f;
	BannerText.Empty();
	BannerTimer = 0.f;
}

void AShiftStoreGameMode::RestartCurrentNight()
{
	if (bHasNightCheckpoint)
	{
		NightIndex = CheckpointNight;
		TotalMonstersWarded = CheckpointWarded;
		TotalShiftsTriggered = CheckpointShifts;
		CollectedCluesMask = CheckpointCluesMask;
		bHasBrassKey = bCheckpointBrassKey;
		bOfficePhoneAnswered = bCheckpointPhoneAnswered;
		Income = CheckpointIncome;
		Losses = CheckpointLosses;
	}
	else
	{
		LoadProgress();
	}
	StartNight(NightIndex);
	Phase = EShiftPhase::Working;
}

void AShiftStoreGameMode::OnAdvanceScreenKey()
{
	if (Phase == EShiftPhase::Title)
	{
		// The primary title action always starts a new run. Resume is explicit [C].
		Income = 0.f;
		Losses = 0.f;
		TotalMonstersWarded = 0;
		TotalShiftsTriggered = 0;
		CollectedCluesMask = 0;
		bHasBrassKey = false;
		bOfficePhoneAnswered = false;
		bOfficePhoneRinging = false;
		bEndingStatsComplete = true;
		for (const TWeakObjectPtr<AShiftResidentActor>& Ptr : Residents)
		{
			if (AShiftResidentActor* R = Ptr.Get()) { R->ResetFirstJumpscareFlag(); }
		}
		StartNight(0);
	}
	else if (Phase == EShiftPhase::NightIntro)
	{
		Phase = EShiftPhase::Working;
		if (!bAutomatedSession)
		{
			bRuleNoteOpen = true;
			RuleNoteAutoHideTimer = 3.6f;
			PlayExternalOrSynthesizedCue(TEXT("cloth_rustle.wav"), 320.f, 0.12f, 0.34f);
		}
		if (NightIndex == 0)
		{
			RequestDialogue(EShiftDialogueEvent::WorkStart);
		}
		PlaySynthesizedCue(520.f, 0.18f, 0.25f);
	}
	else if (Phase == EShiftPhase::Dawn)
	{
		if (NightIndex + 1 < ShiftData::Nights().Num())
		{
			StartNight(NightIndex + 1);
		}
		else
		{
			Phase = EShiftPhase::Ending;
		}
	}
	else if (Phase == EShiftPhase::GameOver)
	{
		RestartCurrentNight();
	}
	else if (Phase == EShiftPhase::Ending)
	{
		NightIndex = 0;
		Income = 0.f;
		Losses = 0.f;
		TotalMonstersWarded = 0;
		TotalShiftsTriggered = 0;
		CollectedCluesMask = 0;
		bHasBrassKey = false;
		bOfficePhoneAnswered = false;
		bOfficePhoneRinging = false;
		bEndingStatsComplete = true;
		for (const TWeakObjectPtr<AShiftResidentActor>& Ptr : Residents)
		{
			if (AShiftResidentActor* R = Ptr.Get()) { R->ResetFirstJumpscareFlag(); }
		}
		SaveProgress();
		StartNight(0);
	}
}

void AShiftStoreGameMode::ContinueSavedGame()
{
	if (Phase == EShiftPhase::Title && bHasSavedProgress && LoadProgress())
	{
		StartNight(NightIndex);
	}
}

void AShiftStoreGameMode::ReturnToTitle()
{
	if (AShiftPlayerCharacter* Player = Cast<AShiftPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->ReleaseFromGrab(false);
		Player->ConsumeHeldItem();
		Player->CrosshairPrompt.Empty();
		Player->HoldProgress = 0.f;
	}
	ClearNightActors();
	for (TActorIterator<AShiftItem> It(GetWorld()); It; ++It) { It->Destroy(); }
	if (Director)
	{
		Director->SetShifted(false);
		Director->ConfigureCrimeSceneForNight(NightIndex);
		Director->SetOfficePhoneRinging(false);
	}
	RefreshStoryClues();
	ResetResidentsForNight(NightIndex);
	BannerText.Empty();
	BannerTimer = 0.f;
	GameOverReason.Empty();
	CloseArchiveReader();
	bRuleNoteOpen = false;
	RuleNoteAutoHideTimer = 0.f;
	RuleNoteRaiseAlpha = 0.f;
	bOfficePhoneRinging = false;
	bHasNightCheckpoint = false;
	// Returning to the title must not overwrite the last dawn checkpoint.
	bHasSavedProgress = LoadProgress();
	Phase = EShiftPhase::Title;
	ResetDialogue();
}

void AShiftStoreGameMode::CycleGuidedTask()
{
	if (!ActiveTasks.IsEmpty()) { GuidedTaskIndex = (GuidedTaskIndex + 1) % ActiveTasks.Num(); }
}

bool AShiftStoreGameMode::GetTaskGuidance(const AShiftPlayerCharacter* Player, FShiftTaskGuidance& Out) const
{
	Out = FShiftTaskGuidance();
	// Clerk guidance never reveals a monster or the position of its hidden demand item.
	const bool bCustomerBlocksGuide = ActiveCustomer.IsValid() && (ActiveCustomer->IsMonsterActive()
		|| ActiveCustomer->State == ECustomerState::WaitingForHelp
		|| ActiveCustomer->State == ECustomerState::WaitingAtCheckout
		|| !HasActiveAnomaly());
	if (!Player || bCustomerBlocksGuide || ActiveTasks.IsEmpty()
		|| (Phase != EShiftPhase::Working && Phase != EShiftPhase::Cleanup)) { return false; }
	AShiftTaskTarget* Task = ActiveTasks[FMath::Clamp(GuidedTaskIndex, 0, ActiveTasks.Num() - 1)].Get();
	if (!Task) { return false; }
	Out.Target = Task;
	Out.Task = Task;
	Out.Location = Task->GetActorLocation();
	Out.TaskLabel = Task->Label;
	if (Task->Type == EShiftTaskType::Restock)
	{
		if (Player->HeldItem.IsValid() && Player->HeldItem->Kind == EShiftItemKind::Carton)
		{
			Out.Action = EShiftGuideAction::DeliverCarton;
		}
		else if (AShiftTaskTarget* Source = CartonSource.Get())
		{
			Out.Action = EShiftGuideAction::CollectCarton;
			Out.Target = Source;
			Out.Location = Source->GetActorLocation();
		}
	}
	else if (Task->Type == EShiftTaskType::Spill)
	{
		Out.Action = EShiftGuideAction::MopFloor;
		if (!Player->HeldItem.IsValid() || Player->HeldItem->Kind != EShiftItemKind::Mop)
		{
			Out.Action = EShiftGuideAction::CollectMop;
			for (TActorIterator<AShiftItem> It(GetWorld()); It; ++It)
			{
				if (It->Kind == EShiftItemKind::Mop && !It->IsHidden())
				{
					Out.Target = *It;
					Out.Location = It->GetActorLocation() + FVector(0.f, 0.f, 20.f);
					return true;
				}
			}
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				if (It->ActorHasTag(TEXT("Tool.Mop")) && !It->IsHidden())
				{
					Out.Action = EShiftGuideAction::CollectMop;
					Out.Target = *It;
					Out.Location = It->GetActorLocation() + FVector(0.f, 0.f, 70.f);
					break;
				}
			}
		}
	}
	if (Task->Type == EShiftTaskType::CookOden) { Out.Action = EShiftGuideAction::CookOden; }
	if (Task->Type == EShiftTaskType::FixAnomaly) { Out.Action = EShiftGuideAction::FixAnomaly; }
	return true;
}

void AShiftStoreGameMode::SpawnTaskFromSpot(int32 SpotIdx)
{
	const TArray<FShiftTaskSpot>& Spots = ShiftData::TaskSpots();
	if (!Spots.IsValidIndex(SpotIdx)) { return; }
	const FShiftTaskSpot& S = Spots[SpotIdx];
	AShiftTaskTarget* T = GetWorld()->SpawnActor<AShiftTaskTarget>(S.Location, FRotator::ZeroRotator);
	if (T)
	{
		T->Setup(S.Type, S.Label, CurrentNightSpec().TaskTimeLimit);
		if (S.Type == EShiftTaskType::CookOden)
		{
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				if (!It->ActorHasTag(TEXT("Interactive.Oden"))) { continue; }
				FVector Origin, Extent;
				It->GetActorBounds(false, Origin, Extent);
				// Keep the whole interaction sphere above the glass cover, clear of its collision.
				T->SetActorLocation(FVector(Origin.X, Origin.Y, Origin.Z + Extent.Z + T->Hitbox->GetScaledSphereRadius() + 6.f));
				break;
			}
		}
		ActiveTasks.Add(T);
	}
}

void AShiftStoreGameMode::SpawnRestockAfterService()
{
	const TArray<FVector>& Spots = ShiftData::RestockSpots();
	const FVector Pos = Spots[CustomersServed % Spots.Num()];
	AShiftTaskTarget* T = GetWorld()->SpawnActor<AShiftTaskTarget>(Pos, FRotator::ZeroRotator);
	if (T)
	{
		T->Setup(EShiftTaskType::Restock, TEXT("Restock sold merchandise"), CurrentNightSpec().TaskTimeLimit);
		ActiveTasks.Insert(T, 0);
	}
}

void AShiftStoreGameMode::SpawnCleanupSpills(int32 Count)
{
	static const FVector SpillLocs[] = {
		FVector(800.f, 320.f, 40.f),
		FVector(600.f, 620.f, 40.f),
		FVector(1050.f, 780.f, 40.f),
		FVector(1220.f, 260.f, 40.f)
	};
	for (int32 i = 0; i < Count; ++i)
	{
		AShiftTaskTarget* T = GetWorld()->SpawnActor<AShiftTaskTarget>(SpillLocs[i % 4], FRotator::ZeroRotator);
		if (T)
		{
			T->Setup(EShiftTaskType::Spill, ShiftLoc::Format(TEXT("Mop floor residue #%d"), {LexToString(i + 1)}), CurrentNightSpec().TaskTimeLimit);
			ActiveTasks.Add(T);
		}
	}
}

void AShiftStoreGameMode::SpawnPostServiceTask()
{
	if (!ActiveTasks.IsEmpty()) { return; }
	if (SalesSinceRestock >= 3)
	{
		SpawnRestockAfterService();
		if (!ActiveTasks.IsEmpty()) { SalesSinceRestock = 0; }
	}
	else
	{
		// One brief chore between customers; alternate shelf facing and hot-food preparation.
		const int32 Spot = ServiceTaskRotation % 2 == 0 ? 5 + (ServiceTaskRotation / 2) % 2 : 10;
		SpawnTaskFromSpot(Spot);
	}
	++ServiceTaskRotation;
	if (!ActiveTasks.IsEmpty())
	{
		BannerText.Empty();
		BannerTimer = 0.f;
	}
}

bool AShiftStoreGameMode::HasActiveAnomaly() const
{
	return ActiveTasks.ContainsByPredicate([](const TWeakObjectPtr<AShiftTaskTarget>& T) {
		return T.IsValid() && T->Type == EShiftTaskType::FixAnomaly;
	});
}

bool AShiftStoreGameMode::HasBlockingChore() const
{
	return ActiveTasks.ContainsByPredicate([](const TWeakObjectPtr<AShiftTaskTarget>& T) {
		return T.IsValid() && T->Type != EShiftTaskType::FixAnomaly;
	});
}

void AShiftStoreGameMode::TriggerMicroShift()
{
	if (Phase != EShiftPhase::Working || HasActiveAnomaly() || (Director && Director->IsShifted())) { return; }
	const TArray<FShiftTaskSpot>& Spots = ShiftData::AnomalySpots();
	if (Spots.IsEmpty()) { return; }
	const int32 AnomalyIdx = NightIndex == 0 && MicroShiftRotation == 0 ? 0 : (NightIndex + MicroShiftRotation) % Spots.Num();
	++MicroShiftRotation;
	const FShiftTaskSpot& S = Spots[AnomalyIdx];
	if (AShiftTaskTarget* T = GetWorld()->SpawnActor<AShiftTaskTarget>(S.Location, FRotator::ZeroRotator))
	{
		T->Setup(EShiftTaskType::FixAnomaly, S.Label, 75.f);
		T->AnomalyIndex = AnomalyIdx;
		ActiveTasks.Add(T);
	}
	if (Director)
	{
		Director->SetMicroShift(AnomalyIdx, true);
		Director->Flicker(0.40f);
	}
	if (AnomalyIdx == 2)
	{
		if (AShiftItem* Knocked = GetWorld()->SpawnActor<AShiftItem>(FVector(350.f, 890.f, 60.f), FRotator::ZeroRotator))
		{
			Knocked->InitProduct(TEXT("Milk"));
			Knocked->SetHeld(false);
		}
	}
	PlayExternalOrSynthesizedCue(TEXT("light_flicker.wav"), 140.f, 0.32f, 0.30f, true);
	SetStatusBanner(ShiftLoc::Format(TEXT("MICRO-SHIFT ANOMALY: %s! Reset it with [Hold E]!"), {ShiftLoc::Text(S.Label)}), 4.f);
}

void AShiftStoreGameMode::ActivateBreakerBox()
{
	if (!Director || !Director->TriggerBreakerOverride(10.f)) { return; }
	PlayExternalOrSynthesizedCue(TEXT("light_flicker.wav"), 140.f, 0.32f, 0.30f, true);
	if (AShiftCustomer* C = ActiveCustomer.Get(); C && C->IsMonsterActive())
	{
		C->AttractToNoise(ShiftData::BreakerLocation);
	}
	SetStatusBanner(TEXT("Emergency Breaker pulled! Normal lights & layout restored for 10s — The noise drew the entity toward the corridor!"), 4.5f);
}

bool AShiftStoreGameMode::TryPlayerPhaseShift()
{
	if (!Director || (Phase != EShiftPhase::Working && Phase != EShiftPhase::Cleanup)) { return false; }
	if (!Director->TogglePlayerPhaseShift()) { return false; }
	bHasUsedPhaseShift = true;
	bShowPhaseShiftPrompt = false;
	PhaseShiftPromptTimer = 0.f;
	if (Director->IsPhaseBurstActive())
	{
		PlayExternalOrSynthesizedCue(TEXT("light_flicker.wav"), 240.f, 0.25f, 0.36f, true);
		HeartbeatPulseAlpha = FMath::Max(HeartbeatPulseAlpha, 0.65f);
		if (AShiftCustomer* C = ActiveCustomer.Get(); C && C->IsMonsterActive() && C->State != ECustomerState::MonsterGrabbing)
		{
			C->Stun(1.2f);
		}
		SetStatusBanner(TEXT("YIN-YANG EYE PULSE! Entity stunned 1.2s — Slip past it!"), 2.5f);
	}
	else if (Director->IsPlayerPhaseShifted())
	{
		PlaySynthesizedCue(78.f, 0.28f, 0.36f, true);
		HeartbeatPulseAlpha = FMath::Max(HeartbeatPulseAlpha, 0.52f);
	}
	else
	{
		PlaySynthesizedCue(520.f, 0.14f, 0.22f, false);
	}
	return true;
}

void AShiftStoreGameMode::OnTaskCompleted(AShiftTaskTarget* Task)
{
	if (!Task) { return; }
	const bool bWasOverdue = Task->IsOverdue();
	if (Task->Type == EShiftTaskType::FixAnomaly && Director)
	{
		Director->SetMicroShift(Task->AnomalyIndex, false);
	}
	ActiveTasks.RemoveAll([Task](const TWeakObjectPtr<AShiftTaskTarget>& P) { return !P.IsValid() || P.Get() == Task; });
	GuidedTaskIndex = 0;
	Task->Destroy();

	// Sanity recovery: overdue tasks stop draining and partially recover; on-time tasks give a small boost
	ModifySanity(bWasOverdue ? ShiftData::OverdueRecover : ShiftData::OnTimeRecover);
	PlayExternalOrSynthesizedCue(TEXT("cloth_rustle.wav"), 660.f, 0.14f, 0.30f);

	if (Phase == EShiftPhase::Cleanup && ActiveTasks.Num() == 0)
	{
		if (TryFinishCleanup()) { return; }
		SetStatusBanner(ShiftLoc::Format(TEXT("Chores done! Put the loose merchandise back on the shelves (%d left)."), {LexToString(CountLooseMerchandise())}), 4.f);
		return;
	}

	SetStatusBanner(ActiveTasks.Num() == 0
		? TEXT("All chores complete. Ready for next customer.")
		: ShiftLoc::Format(TEXT("Chore completed! (%d remaining)"), {LexToString(ActiveTasks.Num())}), 2.5f);
}

void AShiftStoreGameMode::TrySpawnNextCustomer()
{
	if (Phase != EShiftPhase::Working || ActiveCustomer.IsValid() || HasBlockingChore())
	{
		return;
	}
	const FShiftNightSpec& Spec = CurrentNightSpec();
	const TArray<FShiftCustomerSpec>& Roster = ActiveNightCustomers.IsEmpty() ? Spec.Customers : ActiveNightCustomers;
	if (NextCustomerIdx >= Roster.Num())
	{
		if (!ActiveTasks.IsEmpty()) { return; }
		Phase = EShiftPhase::Cleanup;
		SpawnCleanupSpills(Spec.Spills);
		SetStatusBanner(TEXT("All customers served! Equip the Mop in the warehouse and clean the floor before 06:00."), 5.f);
		PlaySynthesizedCue(580.f, 0.25f, 0.25f);
		return;
	}

	const FShiftCustomerSpec& CSpec = Roster[NextCustomerIdx++];
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AShiftCustomer* Cust = GetWorld()->SpawnActor<AShiftCustomer>(ShiftData::OutsideDoor, FRotator(0.f, 90.f, 0.f), SP);
	if (Cust)
	{
		Cust->Init(CSpec);
		ActiveCustomer = Cust;
		PlayExternalOrSynthesizedCue(TEXT("door_chime.wav"), 740.f, 0.22f, 0.35f); // Door chime
		PlayExternalOrSynthesizedCue(TEXT("door_open.wav"), 200.f, 0.12f, 0.32f, false, &ShiftData::InsideDoor);
		SetStatusBanner(TEXT("Door chime: A customer has entered the store. Prioritize customer service!"), 3.5f);
	}
}

void AShiftStoreGameMode::OnCustomerNeedsHelp(AShiftCustomer* Customer)
{
	if (!Customer) { return; }
	PlaySynthesizedCue(480.f, 0.16f, 0.22f);
	BannerText.Empty();
	BannerTimer = 0.f;
}

void AShiftStoreGameMode::OnCustomerHelped(AShiftCustomer* Customer)
{
	if (!Customer) { return; }
	Customer->Speech->SetText(FText::FromString(TEXT("Thanks! Heading to checkout.")));
	Customer->State = ECustomerState::WalkingToCheckout;
	Customer->TargetPos = ShiftData::CheckoutCustomerSpot;
	Customer->StateTimer = 0.f;
	PlaySynthesizedCue(620.f, 0.15f, 0.22f);
}

void AShiftStoreGameMode::OnMonsterWardedOff(AShiftCustomer* Customer)
{
	if (!Customer || Customer->State == ECustomerState::Leaving) { return; }
	++TotalMonstersWarded;
	Income += 10.f;
	ModifySanity(8.f);
	Customer->EyeLight->SetIntensity(0.f);
	Customer->Speech->SetTextRenderColor(FColor(180, 235, 210));
	Customer->Speech->SetText(FText::FromString(ShiftLoc::Text(TEXT("...You knew what I truly wanted."))));
	Customer->BeginLeaving();
	PlayExternalOrSynthesizedCue(TEXT("ward_off.wav"), 760.f, 0.28f, 0.30f);
	SetStatusBanner(TEXT("Disguise seen through! Appeased before the Shift (+$10.00 bonus, +Sanity)."), 4.f);
}

void AShiftStoreGameMode::OnCustomerAtCheckout(AShiftCustomer* Customer)
{
	BannerText.Empty();
	BannerTimer = 0.f;
}

void AShiftStoreGameMode::OnCheckoutCompleted(AShiftCustomer* Customer)
{
	if (Phase != EShiftPhase::Working || !Customer || ActiveCustomer.Get() != Customer || Customer->State != ECustomerState::WaitingAtCheckout) { return; }
	const FShiftProduct* Prod = ShiftData::FindProduct(Customer->Spec.WantedSku);
	const float SalePrice = Prod ? Prod->Price : 4.5f;
	Income += SalePrice;
	++SalesSinceRestock;

	Customer->Speech->SetText(FText::FromString(ShiftLoc::Format(TEXT("Paid +$%.2f"), {FString::Printf(TEXT("%.2f"), SalePrice)})));
	Customer->BeginLeaving();
	PlayExternalOrSynthesizedCue(TEXT("scanner_beep.wav"), 820.f, 0.18f, 0.28f);
	SetStatusBanner(ShiftLoc::Format(TEXT("Sale complete (+$%.2f). The customer is leaving."), {FString::Printf(TEXT("%.2f"), SalePrice)}), 3.f);
}

void AShiftStoreGameMode::ToggleRuleNote()
{
	if (Phase != EShiftPhase::Working && Phase != EShiftPhase::Cleanup) { return; }
	bRuleNoteOpen = !bRuleNoteOpen;
	RuleNoteAutoHideTimer = 0.f;
	if (!bAutomatedSession)
	{
		PlayExternalOrSynthesizedCue(TEXT("cloth_rustle.wav"), 320.f, 0.10f, 0.30f);
	}
}

FString AShiftStoreGameMode::GetOnboardingHint(const AShiftPlayerCharacter* Player) const
{
	if (bAutomatedSession || NightIndex != 0 || Phase != EShiftPhase::Working || bRuleNoteOpen) { return FString(); }
	if (bShowPhaseShiftPrompt && !bHasUsedPhaseShift)
	{
		return TEXT("The air just went ice cold... Press [Q] to glimpse the old scene left in this store (don't look too long).");
	}
	if (const AShiftCustomer* C = ActiveCustomer.Get())
	{
		if (C->IsMonsterActive())
		{
			return TEXT("Run! Follow the cyan beacon to grab the Cursed Relic [E], then offer it at the Main Shrine! Press [Q] to stun if cornered.");
		}
		if (C->State == ECustomerState::WaitingForHelp)
		{
			return TEXT("Watch their posture closely. Press [Tab] to check the Shift Note — press [R] to refuse if abnormal.");
		}
		if (C->State == ECustomerState::WaitingAtCheckout)
		{
			return TEXT("Walk behind the counter and press [E] on the customer or scanner to check them out.");
		}
		return TEXT("A visitor entered. Watch them closely — press [Q] briefly if the store feels wrong.");
	}
	if (HasActiveAnomaly())
	{
		return TEXT("Something feels off in the store... Press [Q] to glimpse the old scene, or hold [E] to fix the anomaly.");
	}
	if (!ActiveTasks.IsEmpty())
	{
		return TEXT("Follow the yellow marker and HOLD [E] to finish your chore. Press [Tab] anytime to check the Shift Note.");
	}
	return FString();
}

void AShiftStoreGameMode::OnCustomerRefused(AShiftCustomer* Customer)
{
	if (Phase != EShiftPhase::Working || !Customer || ActiveCustomer.Get() != Customer) { return; }
	if (Customer->IsMonsterActive() || Customer->State == ECustomerState::Leaving) { return; }
	bRuleNoteOpen = false;
	RuleNoteAutoHideTimer = 0.f;
	if (Customer->Spec.bMonster)
	{
		++TotalMonstersWarded;
		Income += 10.f;
		ModifySanity(8.f);
		Customer->EyeLight->SetIntensity(0.f);
		Customer->Speech->SetTextRenderColor(FColor(180, 235, 210));
		Customer->Speech->SetText(FText::FromString(ShiftLoc::Text(TEXT("...You saw right through me."))));
		Customer->BeginLeaving();
		PlayExternalOrSynthesizedCue(TEXT("ward_off.wav"), 760.f, 0.28f, 0.34f);
		SetStatusBanner(TEXT("Disguise exposed! Refused service and drove it out (+$10.00 bonus, +Sanity)."), 4.2f);
	}
	else
	{
		ModifySanity(-15.f);
		Customer->Speech->SetTextRenderColor(FColor(245, 190, 120));
		Customer->Speech->SetText(FText::FromString(ShiftLoc::Text(TEXT("What is wrong with you?! I'm never coming back!"))));
		Customer->BeginLeaving();
		PlaySynthesizedCue(160.f, 0.25f, 0.30f, true);
		SetStatusBanner(TEXT("Wrong call! That was a normal customer (-15 Sanity)."), 4.0f);
	}
}

void AShiftStoreGameMode::OnMonsterRevealed(AShiftCustomer* Monster, bool bWitnessed)
{
	if (!Monster) { return; }
	CloseArchiveReader();
	++TotalShiftsTriggered;
	if (Director) { Director->SetShifted(true); }

	// Spawn the displaced item the monster demands at one of the backroom/corner spots
	if (AShiftItem* Old = ActiveLostItem.Get()) { Old->Destroy(); }
	const TArray<FVector>& Spots = ShiftData::LostItemSpots();
	const FVector LostPos = Spots[(NightIndex + NextCustomerIdx) % Spots.Num()];
	AShiftItem* Lost = GetWorld()->SpawnActor<AShiftItem>(LostPos, FRotator::ZeroRotator);
	if (Lost)
	{
		Lost->InitProduct(Monster->Spec.MonsterSku);
		Lost->bLostItem = true;
		Lost->SetHeld(false);
		ActiveLostItem = Lost;
	}

	HeartbeatPulseAlpha = 1.f;
	PlayExternalOrSynthesizedCue(TEXT("jumpscare_reveal.wav"), 110.f, 0.65f, 0.40f, true);
	if (bWitnessed) { PlaySynthesizedCue(68.f, 0.42f, 0.42f, true); }
	const FString ItemName = ShiftData::ProductLabel(Monster->Spec.MonsterSku);
	if (bWitnessed)
	{
		RequestDialogue(EShiftDialogueEvent::WitnessReveal);
		SetStatusBanner(TEXT("ENTITY REVEALED! Follow the cyan beacon to grab the Cursed Relic, then offer it at the Shrine!"), 5.f);
	}
	else
	{
		SetStatusBanner(TEXT("Something awakened behind you! Follow the cyan beacon -> offer the Cursed Relic at the Shrine!"), 5.f);
	}
}

void AShiftStoreGameMode::OnMonsterDemandDelivered(AShiftCustomer* Monster)
{
	if (!Monster) { return; }
	if (Director)
	{
		Director->SetShifted(false);
		Director->ConfigureCrimeSceneForNight(NightIndex);
		Director->SetOfficePhoneRinging(false);
	}
	RefreshStoryClues();
	ResetResidentsForNight(NightIndex);
	if (AShiftItem* L = ActiveLostItem.Get()) { L->Destroy(); ActiveLostItem.Reset(); }

	Monster->SatisfyAndLeave();
	ModifySanity(10.f);
	PlaySynthesizedCue(700.f, 0.30f, 0.30f);
	SetStatusBanner(TEXT("Abnormal customer appeased! Store shifting back to normal..."), 4.f);
}

void AShiftStoreGameMode::OnCustomerFinished(AShiftCustomer* Customer)
{
	if (!Customer || ActiveCustomer.Get() != Customer) { return; }
	ActiveCustomer.Reset();
	if (Phase != EShiftPhase::Working) { return; }
	CustomersServed++;
	CustomerSpawnCooldown = 2.0f;

	// Existing chores are reassigned, but no extra work is inserted after the last customer.
	for (TWeakObjectPtr<AShiftTaskTarget>& TP : ActiveTasks)
	{
		if (AShiftTaskTarget* T = TP.Get())
		{
			T->RestartTimer(CurrentNightSpec().TaskTimeLimit);
		}
	}
	if (NextCustomerIdx >= CurrentNightSpec().Customers.Num())
	{
		TrySpawnNextCustomer();
		return;
	}
	SpawnPostServiceTask();
}

void AShiftStoreGameMode::OnItemHitCustomer(AShiftItem* Item, AShiftCustomer* Customer)
{
	if (!Item || !Customer) { return; }
	const FShiftProduct* Prod = ShiftData::FindProduct(Item->Sku);
	const float StunSec = Prod ? Prod->StunSeconds : 2.0f;
	const bool bBreaksProduct = Item->Kind == EShiftItemKind::Product && !Item->bLostItem;
	if (Customer->IsMonsterActive())
	{
		Customer->Stun(StunSec);
		const float Cost = bBreaksProduct ? (Prod ? Prod->Cost : 2.5f) : 0.f;
		SetStatusBanner(ShiftLoc::Format(TEXT("Direct hit! Entity stunned for %.1fs (-$%.2f cost loss)"), {FString::Printf(TEXT("%.1f"), StunSec), FString::Printf(TEXT("%.2f"), Cost)}), 3.f);
	}
	if (bBreaksProduct)
	{
		OnItemBroken(Item, true);
		Item->Destroy();
	}
}

void AShiftStoreGameMode::OnItemBroken(AShiftItem* Item, bool bUsedOnMonster)
{
	if (!Item || Item->Kind != EShiftItemKind::Product || Item->bLostItem) { return; }
	const FShiftProduct* Prod = ShiftData::FindProduct(Item->Sku);
	const float Cost = Prod ? Prod->Cost : 2.5f;
	Losses += Cost;
	PlaySynthesizedCue(180.f, 0.18f, 0.30f, true);
	if (!bUsedOnMonster)
	{
		SetStatusBanner(ShiftLoc::Format(TEXT("Damaged %s (-$%.2f wholesale loss)"), {FString(ShiftData::ProductLabel(Item->Sku)), FString::Printf(TEXT("%.2f"), Cost)}), 2.5f);
	}
	if (Losses >= ShiftData::LossLimit)
	{
		TriggerGameOver(ShiftLoc::Format(TEXT("Store losses reached -$%.2f (Limit: -$%.0f). You were fired."), {FString::Printf(TEXT("%.2f"), Losses), FString::Printf(TEXT("%.0f"), ShiftData::LossLimit)}));
	}
}

void AShiftStoreGameMode::ModifySanity(float Delta, const FString& Reason)
{
	const float PreviousSanity = Sanity;
	Sanity = FMath::Clamp(Sanity + Delta, 0.f, ShiftData::MaxSanity);
	if (!Reason.IsEmpty())
	{
		SetStatusBanner(Reason, 3.f);
	}
	if (Sanity <= 0.f && Phase != EShiftPhase::GameOver)
	{
		TriggerGameOver(TEXT("Your sanity collapsed during the night shift."));
	}
	else if (PreviousSanity >= 35.f && Sanity < 35.f) { RequestDialogue(EShiftDialogueEvent::LowSanity); }
}

void AShiftStoreGameMode::SetStatusBanner(const FString& InText, float Seconds)
{
	BannerText = InText;
	BannerTimer = Seconds;
}

void AShiftStoreGameMode::TriggerGameOver(const FString& Reason)
{
	GameOverReason = Reason;
	Phase = EShiftPhase::GameOver;
	CloseArchiveReader();
	bOfficePhoneRinging = false;
	ResetDialogue();
	if (AShiftPlayerCharacter* P = Cast<AShiftPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0))) { P->ReleaseFromGrab(false); }
	if (Director)
	{
		Director->SetShifted(false);
		Director->ConfigureCrimeSceneForNight(NightIndex);
		Director->SetOfficePhoneRinging(false);
	}
	RefreshStoryClues();
	ResetResidentsForNight(NightIndex);
	PlaySynthesizedCue(95.f, 0.8f, 0.45f, true);
}

const FString& AShiftStoreGameMode::ProgressSlotName() const
{
	return bSelfTestRunning ? SelfTestSaveSlotName : PlayerSaveSlotName;
}

bool AShiftStoreGameMode::SaveProgress()
{
	if (UShiftSaveGame* SG = Cast<UShiftSaveGame>(UGameplayStatics::CreateSaveGameObject(UShiftSaveGame::StaticClass())))
	{
		SG->SavedNightIndex = FMath::Min(NightIndex + (Phase == EShiftPhase::Dawn ? 1 : 0), ShiftData::Nights().Num() - 1);
		SG->CumulativeIncome = Income;
		SG->CumulativeLosses = Losses;
		SG->StatsVersion = 1;
		SG->bEndingStatsComplete = bEndingStatsComplete;
		SG->TotalMonstersWarded = TotalMonstersWarded;
		SG->TotalShiftsTriggered = TotalShiftsTriggered;
		SG->NightStartWarded = Phase == EShiftPhase::Dawn && NightIndex == ShiftData::Nights().Num() - 1 ? CheckpointWarded : TotalMonstersWarded;
		SG->NightStartShifts = Phase == EShiftPhase::Dawn && NightIndex == ShiftData::Nights().Num() - 1 ? CheckpointShifts : TotalShiftsTriggered;
		SG->CollectedCluesMask = CollectedCluesMask;
		SG->bHasBrassKey = bHasBrassKey;
		SG->bOfficePhoneAnswered = bOfficePhoneAnswered;
		return UGameplayStatics::SaveGameToSlot(SG, ProgressSlotName(), 0);
	}
	return false;
}

bool AShiftStoreGameMode::LoadProgress()
{
	NightIndex = 0;
	Income = 0.f;
	Losses = 0.f;
	TotalMonstersWarded = 0;
	TotalShiftsTriggered = 0;
	CollectedCluesMask = 0;
	bHasBrassKey = false;
	bOfficePhoneAnswered = false;
	bOfficePhoneRinging = false;
	bEndingStatsComplete = true;
	if (UGameplayStatics::DoesSaveGameExist(ProgressSlotName(), 0))
	{
		if (UShiftSaveGame* SG = Cast<UShiftSaveGame>(UGameplayStatics::LoadGameFromSlot(ProgressSlotName(), 0)))
		{
			NightIndex = FMath::Clamp(SG->SavedNightIndex, 0, ShiftData::Nights().Num() - 1);
			Income = SG->CumulativeIncome;
			Losses = SG->CumulativeLosses;
			TotalMonstersWarded = SG->StatsVersion > 0 ? SG->NightStartWarded : 0;
			TotalShiftsTriggered = SG->StatsVersion > 0 ? SG->NightStartShifts : 0;
			CollectedCluesMask = SG->CollectedCluesMask;
			bHasBrassKey = SG->bHasBrassKey;
			bOfficePhoneAnswered = SG->bOfficePhoneAnswered;
			bEndingStatsComplete = SG->StatsVersion > 0 ? SG->bEndingStatsComplete : NightIndex == 0;
			return true;
		}
	}
	return false;
}

void AShiftStoreGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickOneShotAudio(DeltaSeconds);
	TickDialogue(DeltaSeconds);
	if (FParse::Param(FCommandLine::Get(), TEXT("ShiftLocalizationTest")))
	{
		TickLocalizationTest(DeltaSeconds);
		return;
	}
	if (bSelfTestRunning)
	{
		TickSelfTest(DeltaSeconds);
		return;
	}

	if (BannerTimer > 0.f) { BannerTimer = FMath::Max(0.f, BannerTimer - DeltaSeconds); }

	// Cross-fade Normal fridge hum <-> Otherworld ancestral hall wind & distant cold bronze bell
	const float ShiftAlpha = Director ? Director->Alpha() : 0.f;
	if (FridgeHumComp) { FridgeHumComp->SetVolumeMultiplier(FMath::Lerp(0.45f, 0.03f, ShiftAlpha)); }
	if (OtherworldAmbienceComp) { OtherworldAmbienceComp->SetVolumeMultiplier(FMath::Lerp(0.001f, 0.52f, ShiftAlpha)); }

	// Keep procedural ambience buffers fed
	AudioFeedTimer += DeltaSeconds;
	if (AudioFeedTimer >= 1.0f)
	{
		AudioFeedTimer = 0.f;
		if (FridgeHumComp && FridgeHumComp->IsPlaying())
		{
			if (USoundWaveProcedural* Wave = Cast<USoundWaveProcedural>(FridgeHumComp->Sound); Wave && Wave->GetAvailableAudioByteCount() < 22050 * 2)
			{
				const int32 Samples = 22050;
				TArray<int16> Pcm;
				Pcm.SetNumUninitialized(Samples);
				for (int32 i = 0; i < Samples; ++i)
				{
					const float T = static_cast<float>(i) / 22050.f;
					const float Val = 0.55f * FMath::Sin(2.f * PI * 60.f * T) + 0.30f * FMath::Sin(2.f * PI * 120.f * T);
					Pcm[i] = static_cast<int16>(Val * 2600.f);
				}
				Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
			}
		}
		if (OtherworldAmbienceComp && OtherworldAmbienceComp->IsPlaying())
		{
			if (USoundWaveProcedural* Wave = Cast<USoundWaveProcedural>(OtherworldAmbienceComp->Sound); Wave && Wave->GetAvailableAudioByteCount() < 22050 * 2)
			{
				const int32 Samples = 22050;
				TArray<int16> Pcm;
				Pcm.SetNumUninitialized(Samples);
				float SmoothNoise = 0.f;
				for (int32 i = 0; i < Samples; ++i)
				{
					const float T = static_cast<float>(i) / 22050.f;
					SmoothNoise = SmoothNoise * 0.96f + FMath::FRandRange(-1.f, 1.f) * 0.04f;
					const float Drone = 0.45f * FMath::Sin(2.f * PI * 41.f * T) + 0.25f * FMath::Sin(2.f * PI * 61.5f * T) + SmoothNoise * 1.4f;
					Pcm[i] = static_cast<int16>(FMath::Clamp(Drone * 3600.f, -32000.f, 32000.f));
				}
				Wave->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
			}
		}
	}

	// Occasional eerie distant bronze bell chime while inside the Chinese ancestral hall Otherworld
	if (!bAutomatedSession && ShiftAlpha > 0.55f && (Phase == EShiftPhase::Working || Phase == EShiftPhase::Cleanup))
	{
		OtherworldChimeTimer -= DeltaSeconds;
		if (OtherworldChimeTimer <= 0.f)
		{
			OtherworldChimeTimer = FMath::FRandRange(4.8f, 8.2f);
			USoundWaveProcedural* Bell = NewObject<USoundWaveProcedural>(this);
			Bell->SetSampleRate(22050);
			Bell->NumChannels = 1;
			Bell->Duration = 0.85f;
			const int32 BellSamples = FMath::RoundToInt(22050.f * 0.85f);
			TArray<int16> BellPcm;
			BellPcm.SetNumUninitialized(BellSamples);
			for (int32 i = 0; i < BellSamples; ++i)
			{
				const float T = static_cast<float>(i) / 22050.f;
				const float Env = FMath::Exp(-T * 4.2f);
				const float Sig = 0.50f * FMath::Sin(2.f * PI * 880.f * T)
					+ 0.30f * FMath::Sin(2.f * PI * 1318.f * T)
					+ 0.20f * FMath::Sin(2.f * PI * 2110.f * T);
				BellPcm[i] = static_cast<int16>(FMath::Clamp(Sig * Env * 6800.f, -32000.f, 32000.f));
			}
			Bell->QueueAudio(reinterpret_cast<const uint8*>(BellPcm.GetData()), BellPcm.Num() * sizeof(int16));
			PlayOneShotWave(Bell, 0.85f, 0.32f);
		}
	}
	else
	{
		OtherworldChimeTimer = FMath::Min(OtherworldChimeTimer, 1.8f);
	}

	if (Phase != EShiftPhase::Working && Phase != EShiftPhase::Cleanup) { return; }

	RefreshStoryClues();

	// Night 2+ late-night ringing back-office phone event
	if (!bAutomatedSession && NightIndex >= 1 && !bOfficePhoneAnswered)
	{
		if (!bOfficePhoneRinging)
		{
			if (OfficePhoneTriggerTimer > 0.f)
			{
				OfficePhoneTriggerTimer = FMath::Max(0.f, OfficePhoneTriggerTimer - DeltaSeconds);
				if (OfficePhoneTriggerTimer <= 0.f)
				{
					bOfficePhoneRinging = true;
					OfficePhoneRingInterval = 0.2f;
					if (Director) { Director->SetOfficePhoneRinging(true); }
					SetStatusBanner(TEXT("The office phone is ringing in the backroom..."), 5.5f);
				}
			}
		}
		else
		{
			OfficePhoneRingInterval -= DeltaSeconds;
			if (OfficePhoneRingInterval <= 0.f)
			{
				OfficePhoneRingInterval = 3.2f;
				const FVector PhoneLoc = Director ? Director->GetOfficePhoneLocation() : FVector(1135.f, 1490.f, 84.f);
				PlayExternalOrSynthesizedCue(TEXT("phone_ring.wav"), 920.f, 0.42f, 0.46f, false, &PhoneLoc);
			}
		}
	}

	if (RuleNoteAutoHideTimer > 0.f)
	{
		RuleNoteAutoHideTimer = FMath::Max(0.f, RuleNoteAutoHideTimer - DeltaSeconds);
		if (RuleNoteAutoHideTimer <= 0.f) { bRuleNoteOpen = false; }
	}
	const float TargetNoteAlpha = bRuleNoteOpen ? 1.f : 0.f;
	RuleNoteRaiseAlpha = FMath::FInterpConstantTo(RuleNoteRaiseAlpha, TargetNoteAlpha, DeltaSeconds, 5.5f);
	if (PhaseShiftPromptTimer > 0.f)
	{
		PhaseShiftPromptTimer = FMath::Max(0.f, PhaseShiftPromptTimer - DeltaSeconds);
		if (PhaseShiftPromptTimer <= 0.f) { bShowPhaseShiftPrompt = false; }
	}

	// 1. Overdue task sanity drain (stacks across overdue tasks)
	int32 OverdueCount = 0;
	for (const TWeakObjectPtr<AShiftTaskTarget>& TP : ActiveTasks)
	{
		if (const AShiftTaskTarget* T = TP.Get())
		{
			if (T->IsOverdue()) { ++OverdueCount; }
		}
	}
	if (OverdueCount > 0)
	{
		ModifySanity(-ShiftData::OverdueDrainPerSec * OverdueCount * DeltaSeconds);
	}

	// 2. Monster line-of-sight, grab sanity drain, progressive [Q] Otherworld drain & recovery, and proximity heartbeat pulse
	HeartbeatPulseAlpha = FMath::Max(0.f, HeartbeatPulseAlpha - DeltaSeconds * 2.2f);
	if (Director && Director->IsPlayerPhaseShifted())
	{
		OtherworldStaySeconds += DeltaSeconds;
		// First 8s: free grace period to inspect the ancestral hall; 8..22s: gentle -0.9/s; >22s: escalating -2.6/s
		float DrainRate = 0.f;
		if (OtherworldStaySeconds > 22.f) { DrainRate = 2.6f; }
		else if (OtherworldStaySeconds > 8.f) { DrainRate = 0.9f; }

		if (DrainRate > 0.f)
		{
			const float Drain = DrainRate * DeltaSeconds;
			OtherworldSanityDebt = FMath::Min(ShiftData::MaxSanity, OtherworldSanityDebt + Drain);
			ModifySanity(-Drain);
		}
		HeartbeatTimer -= DeltaSeconds;
		if (HeartbeatTimer <= 0.f)
		{
			HeartbeatTimer = OtherworldStaySeconds > 22.f ? 1.35f : 2.15f;
			HeartbeatPulseAlpha = FMath::Max(HeartbeatPulseAlpha, OtherworldStaySeconds > 8.f ? 0.36f : 0.16f);
			if (!bAutomatedSession && OtherworldStaySeconds > 6.f) { PlayHeartbeatCue(OtherworldStaySeconds > 22.f ? 0.65f : 0.35f, true); }
		}
	}
	else
	{
		OtherworldStaySeconds = FMath::Max(0.f, OtherworldStaySeconds - DeltaSeconds * 2.5f);
		// Slowly recover only the temporary sanity spent peeking into the Otherworld when safely back in Normal store
		const bool bSafeInNormal = (!Director || !Director->IsShifted()) && OverdueCount == 0
			&& (!ActiveCustomer.IsValid() || !ActiveCustomer->IsMonsterActive());
		if (bSafeInNormal && OtherworldSanityDebt > 0.01f && Sanity < ShiftData::MaxSanity)
		{
			const float Recover = FMath::Min(OtherworldSanityDebt, 2.0f * DeltaSeconds);
			OtherworldSanityDebt = FMath::Max(0.f, OtherworldSanityDebt - Recover);
			ModifySanity(Recover);
		}
	}
	if (AShiftCustomer* C = ActiveCustomer.Get())
	{
		if (C->State == ECustomerState::MonsterGrabbing)
		{
			ModifySanity(-ShiftData::GrabbedDrainPerSec * DeltaSeconds);
		}
		else if (C->IsMonsterActive() && C->bSeeingPlayer)
		{
			ModifySanity(-ShiftData::SeenDrainPerSec * DeltaSeconds);
		}

		if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
		{
			const float Dist = FVector::Dist2D(Player->GetActorLocation(), C->GetActorLocation());
			const bool bActiveThreat = C->IsMonsterActive() || (C->Spec.bMonster && C->State == ECustomerState::WaitingForHelp && Dist < 420.f);
			if (bActiveThreat && Dist < 950.f)
			{
				const float Tension = FMath::Clamp(1.f - (Dist - 120.f) / 830.f, 0.15f, 1.f);
				HeartbeatTimer -= DeltaSeconds;
				if (HeartbeatTimer <= 0.f)
				{
					HeartbeatTimer = Tension > 0.65f ? 1.15f : 1.75f;
					HeartbeatPulseAlpha = FMath::Max(HeartbeatPulseAlpha, FMath::Lerp(0.25f, 0.85f, Tension));
					if (!bAutomatedSession) { PlayHeartbeatCue(Tension, false); }
				}
			}
		}
	}

	// 3. Night 1 eerie foreshadowing flickers
	if (CurrentNightSpec().bEerieEvents && Director && !Director->IsShifted())
	{
		EerieFlickerTimer -= DeltaSeconds;
		if (EerieFlickerTimer <= 0.f)
		{
			EerieFlickerTimer = FMath::FRandRange(16.f, 26.f);
			Director->Flicker(0.65f);
			PlayExternalOrSynthesizedCue(TEXT("light_flicker.wav"), 90.f, 0.25f, 0.26f, true);
			if (!bAutomatedSession && !bHasUsedPhaseShift)
			{
				bShowPhaseShiftPrompt = true;
				PhaseShiftPromptTimer = 10.f;
				SetStatusBanner(TEXT("The air just went ice cold... Your Yin-Yang Eye burns. Press [Q] to open it!"), 5.5f);
			}
		}
	}

	// 3b. Cleanup ends only after the floor is tidy: loose products must be put back on shelves.
	if (Phase == EShiftPhase::Cleanup && ActiveTasks.IsEmpty() && TryFinishCleanup()) { return; }

	// 3c. Periodic localized micro-shifts (can happen in parallel while a customer is browsing/waiting)
	if (!bAutomatedSession && Phase == EShiftPhase::Working && Director && !Director->IsShifted()
		&& CustomersServed + (ActiveCustomer.IsValid() ? 1 : 0) > 0 && !HasActiveAnomaly())
	{
		MicroShiftTimer -= DeltaSeconds;
		if (MicroShiftTimer <= 0.f)
		{
			MicroShiftTimer = FMath::FRandRange(32.f, 45.f) - NightIndex * 4.f;
			TriggerMicroShift();
		}
	}
	if (HasActiveAnomaly())
	{
		if (AShiftCustomer* C = ActiveCustomer.Get(); C && C->Spec.bMonster && C->State == ECustomerState::WaitingForHelp)
		{
			C->StateTimer += DeltaSeconds * 0.45f;
		}
	}

	// 4. Spawn next customer when blocking chores are done and store is clear (micro-shift anomalies can run in parallel)
	if (Phase == EShiftPhase::Working && !ActiveCustomer.IsValid() && !HasBlockingChore())
	{
		CustomerSpawnCooldown -= DeltaSeconds;
		if (CustomerSpawnCooldown <= 0.f)
		{
			TrySpawnNextCustomer();
		}
	}
}

void AShiftStoreGameMode::ShiftForceState(int32 bShifted)
{
	if (Director)
	{
		Director->SetShifted(bShifted != 0);
	}
}

void AShiftStoreGameMode::ShiftSkipNight()
{
	ClearNightActors();
	Phase = EShiftPhase::Dawn;
	SaveProgress();
}

void AShiftStoreGameMode::SpawnStoryClues()
{
	UWorld* W = GetWorld();
	if (!W) { return; }
	for (TWeakObjectPtr<AShiftClueActor>& Old : StoryClues)
	{
		if (AShiftClueActor* Ptr = Old.Get()) { Ptr->Destroy(); }
	}
	StoryClues.Empty();

	struct FClueSpec
	{
		int32 Id;
		int32 MinNight;
		FVector Pos;
		float Yaw;
		bool bOtherworld;
		bool bNormal;
		bool bKey;
		bool bNeedKey;
		bool bNeedPhone;
		const TCHAR* Title;
		const TCHAR* Body;
	};
	const FClueSpec Specs[] = {
		{ 0, 0, FVector(1045.f, 1485.f, 81.f), 14.f, false, true, false, false, false,
			TEXT("FILE 01 / LIN MO'S HANDOVER NOTE"),
			TEXT("Do not believe the manager. This store was built directly over the burned Shen ancestral hall. If the lights flicker, press [Q] and check the back warehouse — the shelves are hiding what is still buried here.") },
		{ 1, 0, FVector(340.f, 1455.f, 12.f), -22.f, true, false, false, false, false,
			TEXT("FILE 02 / YELLOWED NEWSPAPER CLIPPING (18 YEARS AGO)"),
			TEXT("Three members of the Shen family died in the midnight fire. Police sealed the hall, yet demolition crews refused to touch the heavy black coffin beneath the floorboards. A convenience store was erected directly over the site.") },
		{ 2, 1, FVector(1548.f, 1350.f, 88.f), 90.f, false, true, false, false, false,
			TEXT("FILE 03 / CRACKED BADGE 'CLERK #04'"),
			TEXT("Found beside the restroom sink with dried crimson smears: 'There are three incense sticks on the counter shrine. One burns out each night. When the last ember dies, the empty coffin chooses a replacement.'") },
		{ 3, 1, FVector(1090.f, 1485.f, 81.f), -12.f, false, true, false, false, true,
			TEXT("FILE 04 / MANAGER'S HIDDEN LEDGER"),
			TEXT("Four night clerks vanished in two years — every six months like clockwork. Tucked behind the ledger is a faded land deed from 18 years ago: the manager bought the burned Shen plot for pennies right after the fire, and hires high-pay clerks to keep the ancestral incense lit in his place.") },
		{ 4, 2, FVector(800.f, 450.f, 56.f), 8.f, true, false, false, false, false,
			TEXT("FILE 05 / TORN SHEN FAMILY REGISTER"),
			TEXT("Pulled from inside the overturned coffin. The last three names are written in fresh ink: Clerk #02, Clerk #03, Lin Mo (#04). Beneath Lin Mo's name is a blank line stamped: 'TONIGHT'S CLERK'.") },
		{ -1, 2, FVector(1122.f, 1525.f, 81.f), 32.f, false, true, true, false, false,
			TEXT("TARNISHED BRASS KEY"),
			TEXT("Engraved with the character 'SHEN'. Fits the locked iron casket hidden beneath the rear ancestral altar in the Otherworld [Q].") },
		{ 5, 2, FVector(800.f, 932.f, 48.f), 0.f, true, false, false, true, false,
			TEXT("FILE 06 / THE SOUL-BINDING DEED"),
			TEXT("Sealed inside the iron casket: 'The arsonist bolted the doors from outside and raised a shop over our ashes. Do not guard his incense. Name the dead, survive until dawn, and the deed turns to ash so the Shen family may rest.'") }
	};

	for (const FClueSpec& S : Specs)
	{
		if (AShiftClueActor* Clue = W->SpawnActor<AShiftClueActor>(S.Pos, FRotator(0.f, S.Yaw, 0.f)))
		{
			Clue->Configure(S.Id, S.MinNight, S.bOtherworld, S.bNormal, S.bKey, S.bNeedKey, S.bNeedPhone, S.Title, S.Body);
			StoryClues.Add(Clue);
		}
	}
	RefreshStoryClues();
}

void AShiftStoreGameMode::RefreshStoryClues()
{
	const bool bShifted = Director && Director->IsEffectiveShifted();
	for (TWeakObjectPtr<AShiftClueActor>& Ptr : StoryClues)
	{
		if (AShiftClueActor* Clue = Ptr.Get())
		{
			Clue->RefreshVisualState(NightIndex, bShifted, CollectedCluesMask, bHasBrassKey, bOfficePhoneAnswered);
		}
	}
}

int32 AShiftStoreGameMode::GetCollectedClueCount() const
{
	int32 Count = 0;
	for (int32 i = 0; i < TotalStoryClues; ++i)
	{
		if ((CollectedCluesMask & (1 << i)) != 0) { ++Count; }
	}
	return Count;
}

bool AShiftStoreGameMode::InteractWithClue(AShiftClueActor* Clue)
{
	if (!Clue) { return false; }
	const bool bShifted = Director && Director->IsEffectiveShifted();
	if (!Clue->IsCurrentlyVisible(NightIndex, bShifted, CollectedCluesMask, bHasBrassKey, bOfficePhoneAnswered))
	{
		return false;
	}
	if (Clue->bRequiresBrassKey && !bHasBrassKey)
	{
		PlaySynthesizedCue(170.f, 0.16f, 0.28f, true);
		SetStatusBanner(TEXT("The iron casket is locked — find the brass key in the Manager's Office (Normal world)."), 4.2f);
		return false;
	}
	if (Clue->bIsBrassKey)
	{
		bHasBrassKey = true;
		PlayExternalOrSynthesizedCue(TEXT("item_pickup.wav"), 840.f, 0.18f, 0.34f);
		SetStatusBanner(TEXT("Picked up Tarnished Brass Key! Use [Q] and unlock the casket at the rear altar."), 4.8f);
	}
	else if (Clue->ClueId >= 0 && Clue->ClueId < TotalStoryClues)
	{
		CollectedCluesMask |= (1 << Clue->ClueId);
		PlayExternalOrSynthesizedCue(TEXT("cloth_rustle.wav"), 440.f, 0.16f, 0.34f);
		if (!bAutomatedSession)
		{
			bRuleNoteOpen = false;
			RuleNoteAutoHideTimer = 0.f;
			bArchiveReaderOpen = true;
			ActiveArchiveTitleKey = Clue->TitleKey;
			ActiveArchiveBodyKey = Clue->BodyKey;
		}
		SetStatusBanner(ShiftLoc::Format(TEXT("Archive collected (%d / %d): %s"), { LexToString(GetCollectedClueCount()), LexToString(TotalStoryClues), ShiftLoc::Text(Clue->TitleKey) }), 4.5f);
	}
	RefreshStoryClues();
	return true;
}

bool AShiftStoreGameMode::AnswerOfficePhone()
{
	if (!bOfficePhoneRinging || bOfficePhoneAnswered) { return false; }
	bOfficePhoneRinging = false;
	bOfficePhoneAnswered = true;
	if (Director) { Director->SetOfficePhoneRinging(false); }
	PlaySynthesizedCue(118.f, 0.65f, 0.32f, true);
	SubtitleText = ShiftLoc::Text(TEXT("...Get out... don't let the third incense burn out... check the desk drawer..."));
	SubtitleTime = 6.5f;
	SubtitlePriority = 2;
	SetStatusBanner(TEXT("The line went dead... Something slid out onto the Manager's desk!"), 4.8f);
	for (const TWeakObjectPtr<AShiftResidentActor>& Ptr : Residents)
	{
		if (AShiftResidentActor* R = Ptr.Get(); R && R->GetKind() == EShiftResidentKind::LinMoEcho)
		{
			R->TriggerOfficeLinMoAppearance();
		}
	}
	RefreshStoryClues();
	return true;
}

void AShiftStoreGameMode::SpawnResidents()
{
	UWorld* W = GetWorld();
	if (!W) { return; }
	for (TWeakObjectPtr<AShiftResidentActor>& Old : Residents)
	{
		if (AShiftResidentActor* Ptr = Old.Get()) { Ptr->Destroy(); }
	}
	Residents.Empty();

	const EShiftResidentKind Kinds[] = {
		EShiftResidentKind::Steward,
		EShiftResidentKind::WellLady,
		EShiftResidentKind::LinMoEcho,
		EShiftResidentKind::WindowPeeker
	};
	for (EShiftResidentKind K : Kinds)
	{
		if (AShiftResidentActor* R = W->SpawnActor<AShiftResidentActor>(FVector(800.f, 800.f, -500.f), FRotator::ZeroRotator))
		{
			R->Configure(K);
			Residents.Add(R);
		}
	}
}

void AShiftStoreGameMode::ResetResidentsForNight(int32 InNightIndex)
{
	for (const TWeakObjectPtr<AShiftResidentActor>& Ptr : Residents)
	{
		if (AShiftResidentActor* R = Ptr.Get())
		{
			R->ResetForNight(InNightIndex);
		}
	}
}

void AShiftStoreGameMode::CloseArchiveReader()
{
	bArchiveReaderOpen = false;
}

FString AShiftStoreGameMode::GetInvestigationLead() const
{
	if (bOfficePhoneRinging)
	{
		return ShiftLoc::Text(TEXT("LEAD: Answer the ringing telephone in the Manager's Office"));
	}
	if ((CollectedCluesMask & (1 << 0)) == 0)
	{
		return ShiftLoc::Text(TEXT("LEAD: Inspect the Manager's Office desk in the backroom"));
	}
	if ((CollectedCluesMask & (1 << 1)) == 0)
	{
		return ShiftLoc::Text(TEXT("LEAD: Press [Q] and search the back Warehouse in the Otherworld"));
	}
	if (NightIndex >= 1 && (CollectedCluesMask & (1 << 2)) == 0)
	{
		return ShiftLoc::Text(TEXT("LEAD: Inspect the Staff Restroom sink in the backroom"));
	}
	if (NightIndex >= 1 && bOfficePhoneAnswered && (CollectedCluesMask & (1 << 3)) == 0)
	{
		return ShiftLoc::Text(TEXT("LEAD: Read the hidden ledger on the Manager's Office desk"));
	}
	if (NightIndex >= 2 && (CollectedCluesMask & (1 << 4)) == 0)
	{
		return ShiftLoc::Text(TEXT("LEAD: Press [Q] and inspect the overturned center coffin"));
	}
	if (NightIndex >= 2 && !bHasBrassKey)
	{
		return ShiftLoc::Text(TEXT("LEAD: Find the tarnished brass key on the Manager's Office desk"));
	}
	if (NightIndex >= 2 && bHasBrassKey && (CollectedCluesMask & (1 << 5)) == 0)
	{
		return ShiftLoc::Text(TEXT("LEAD: Press [Q] and unlock the casket beneath the rear altar"));
	}
	if (GetCollectedClueCount() >= TotalStoryClues)
	{
		return ShiftLoc::Text(TEXT("TRUTH UNCOVERED (6/6): Survive until dawn to break the deed!"));
	}
	return FString();
}
