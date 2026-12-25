#include "CoreMinimal.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/InputThread.h"
#include "Misc/App.h"
#include "ProofRate.h"

class FPetalwakeModule final : public FDefaultGameModuleImpl
{
  public:
    virtual void StartupModule() override
    {
        FDefaultGameModuleImpl::StartupModule();
        // Set the interval before the first world tick. Doing this in
        // AAlpineMode::Tick misses the engine's initial time context.
        const TCHAR *cmd = FCommandLine::Get();
        // A hidden Metal window can still ask macOS for relative mouse
        // input. Disable both activation paths before the first viewport
        // reads its defaults. Keep these changes local to this process.
        if (FParse::Param(cmd, TEXT("RenderOffscreen")) && !IsRunningCommandlet())
        {
            auto *input = GetMutableDefault<UInputSettings>();
            input->bCaptureMouseOnLaunch = false;
            input->DefaultViewportMouseCaptureMode = EMouseCaptureMode::NoCapture;
            input->DefaultViewportMouseLockMode = EMouseLockMode::DoNotLock;
            if (FSlateApplication::IsInitialized())
            {
                auto &slate = FSlateApplication::Get();
                // Slate normally switches back to the hardware cursor on
                // the fourth mouse move. Keep native events out of the
                // synthetic player for the life of this offscreen process.
                FInputThread::FScopedSuspend pause;
                auto app = slate.GetPlatformApplication();
                app->ShutdownInputProcessing();
                app->SetMessageHandler(MakeShared<FGenericApplicationMessageHandler>());
                app->InitializeInputProcessing();
                slate.UsePlatformCursorForCursorUser(false);
            }
        }
        FString directory;
        if (FParse::Value(cmd, TEXT("ProofDir="), directory) && !directory.IsEmpty())
        {
            if (const int hz = Spring::filmRate(cmd))
            {
                FApp::SetFixedDeltaTime(1. / double(hz));
                FApp::SetUseFixedTimeStep(true);
            }
        }
    }
};
IMPLEMENT_PRIMARY_GAME_MODULE(FPetalwakeModule, Petalwake, "Petalwake");
