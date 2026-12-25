#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Alpine.generated.h"

struct FValley;
UCLASS()
class AAlpineMode : public AGameModeBase
{
    GENERATED_BODY()
  public:
    AAlpineMode();
    void BeginPlay() override;
    void Tick(float Delta) override;
    void EndPlay(const EEndPlayReason::Type Reason) override;
    FValley *Valley = nullptr;
};
UCLASS()
class APostalHUD : public AHUD
{
    GENERATED_BODY()
  public:
    void BeginPlay() override;
    void DrawHUD() override;
  private:
    UPROPERTY(Transient)
    TObjectPtr<class UTexture2D> Survey;
};
