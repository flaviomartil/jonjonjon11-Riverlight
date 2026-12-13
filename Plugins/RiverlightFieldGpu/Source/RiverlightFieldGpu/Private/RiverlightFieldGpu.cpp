#include "RiverlightFieldGpu.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GlobalShader.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RHIGPUReadback.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "ShaderParameterStruct.h"
#include "TextureResource.h"

DEFINE_LOG_CATEGORY_STATIC(LogRiverlightFieldGpu, Log, All);

namespace
{
constexpr int32 ThreadsPerGroup = 128;
constexpr int32 MaxParticles = 1000000;

struct FParticleState
{
    FVector4f OffsetCm;
    FVector4f VelocityCmPerSecond;
};

static_assert(sizeof(FParticleState) == sizeof(float) * 8);
static_assert(sizeof(FVector4f) == sizeof(float) * 4);

class FRiverlightFieldCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FRiverlightFieldCS);
    SHADER_USE_PARAMETER_STRUCT(FRiverlightFieldCS, FGlobalShader);

    BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
        SHADER_PARAMETER(uint32, ParticleCount)
        SHADER_PARAMETER(uint32, OutputWidth)
        SHADER_PARAMETER(FVector3f, SweepStartCm)
        SHADER_PARAMETER(FVector3f, SweepEndCm)
        SHADER_PARAMETER(float, DeltaSeconds)
        SHADER_PARAMETER(float, RadiusCm)
        SHADER_PARAMETER(float, AccelerationCmPerSecondSquared)
        SHADER_PARAMETER(float, VelocityRetention)
        SHADER_PARAMETER(float, MaxOffsetCm)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, SpawnPositions)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FParticleState>, InputParticles)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FParticleState>, OutputParticles)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputOffsets)
    END_SHADER_PARAMETER_STRUCT()

    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
    {
        return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
    }

    static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& Parameters, FShaderCompilerEnvironment& Environment)
    {
        FGlobalShader::ModifyCompilationEnvironment(Parameters, Environment);
        Environment.SetDefine(TEXT("THREADS_PER_GROUP"), ThreadsPerGroup);
    }
};

IMPLEMENT_GLOBAL_SHADER(FRiverlightFieldCS, "/Plugin/RiverlightFieldGpu/RiverlightField.usf", "MainCS", SF_Compute);

struct FFieldState
{
    TRefCountPtr<FRDGPooledBuffer> Spawns;
    TRefCountPtr<FRDGPooledBuffer> Particles[2];
    int32 ParticleCount = 0;
    int32 CurrentIndex = 0;
};

// Owned and accessed by the render thread. The resource address identifies one fixed-size target.
TMap<FTextureRenderTargetResource*, FFieldState> GFieldStates;

FTextureRenderTargetResource* GetOutputResource(UTextureRenderTarget2D* Output)
{
    check(IsInGameThread());
    if (!Output || !Output->bCanCreateUAV || Output->bNeedsTwoCopies || Output->GetFormat() != PF_A32B32G32R32F)
    {
        return nullptr;
    }
    return Output->GameThread_GetRenderTargetResource();
}

FRHITexture* GetOutputTexture(FTextureRenderTargetResource* OutputResource)
{
    if (GUsingNullRHI || !IsFeatureLevelSupported(GMaxRHIShaderPlatform, ERHIFeatureLevel::SM5))
    {
        return nullptr;
    }
    FRHITexture* Texture = OutputResource->GetRenderTargetTexture().GetReference();
    return Texture && Texture->GetNumSamples() == 1 && EnumHasAnyFlags(Texture->GetFlags(), TexCreate_UAV) ? Texture : nullptr;
}

struct FReadbackRequest
{
    TAtomic<bool> bFinished{false};
    TAtomic<bool> bPollEnqueued{false};
    TFunction<void(TArray<FVector4f>)> Completion;
    TUniquePtr<FRHIGPUTextureReadback> Readback;
    double Deadline = 0.0;
    int32 ParticleCount = 0;
    int32 TextureWidth = 0;
};

void CompleteReadback(FReadbackRequest& Request, TArray<FVector4f> Pixels = {})
{
    Request.Readback.Reset();
    Request.bFinished.Store(true);
    AsyncTask(ENamedThreads::GameThread, [Completion = MoveTemp(Request.Completion), Pixels = MoveTemp(Pixels)]() mutable
    {
        Completion(MoveTemp(Pixels));
    });
}
}

void FRiverlightFieldGpu::EnqueueReset(UTextureRenderTarget2D* Output, TArray<FVector3f> SpawnPositions)
{
    FTextureRenderTargetResource* Resource = GetOutputResource(Output);
    const int32 Count = SpawnPositions.Num();
    if (!Resource || Count < 1 || Count > MaxParticles || int64(Count) > int64(Output->SizeX) * Output->SizeY ||
        SpawnPositions.ContainsByPredicate([](const FVector3f& Position) { return Position.ContainsNaN(); }))
    {
        UE_LOG(LogRiverlightFieldGpu, Warning, TEXT("Particle field reset requires finite seeds and a sized, single-copy RGBA32f UAV target."));
        return;
    }

    ENQUEUE_RENDER_COMMAND(RiverlightFieldReset)([Resource, SpawnPositions = MoveTemp(SpawnPositions)](FRHICommandListImmediate& RHICmdList)
    {
        FRHITexture* Texture = GetOutputTexture(Resource);
        if (!Texture)
        {
            UE_LOG(LogRiverlightFieldGpu, Warning, TEXT("Particle field reset could not open an SM5+ UAV texture."));
            return;
        }

        FFieldState& Field = GFieldStates.FindOrAdd(Resource);
        Field.ParticleCount = SpawnPositions.Num();
        Field.CurrentIndex = 0;

        TArray<FVector4f> Spawns;
        Spawns.Reserve(Field.ParticleCount);
        for (const FVector3f& Position : SpawnPositions)
        {
            Spawns.Emplace(Position, 0.0f);
        }
        TArray<FParticleState> ZeroState;
        ZeroState.SetNumZeroed(Field.ParticleCount);

        FRDGBuilder GraphBuilder(RHICmdList);
        FRDGBufferRef SpawnBuffer = CreateStructuredBuffer(GraphBuilder, TEXT("RiverlightField.Spawns"), Spawns);
        FRDGBufferRef ParticlesA = CreateStructuredBuffer(GraphBuilder, TEXT("RiverlightField.ParticlesA"), ZeroState);
        FRDGBufferRef ParticlesB = CreateStructuredBuffer(GraphBuilder, TEXT("RiverlightField.ParticlesB"), ZeroState);
        GraphBuilder.QueueBufferExtraction(SpawnBuffer, &Field.Spawns, ERHIAccess::SRVCompute);
        GraphBuilder.QueueBufferExtraction(ParticlesA, &Field.Particles[0], ERHIAccess::SRVCompute);
        GraphBuilder.QueueBufferExtraction(ParticlesB, &Field.Particles[1], ERHIAccess::SRVCompute);

        FRDGTextureRef OutputTexture = RegisterExternalTexture(GraphBuilder, Texture, TEXT("RiverlightField.Offsets"));
        AddClearUAVPass(GraphBuilder, GraphBuilder.CreateUAV(OutputTexture), FLinearColor::Transparent);
        GraphBuilder.SetTextureAccessFinal(OutputTexture, ERHIAccess::SRVMask);
        GraphBuilder.Execute();
    });
}

void FRiverlightFieldGpu::EnqueueStep(UTextureRenderTarget2D* Output, const FRiverlightFieldGpuStep& Step)
{
    FTextureRenderTargetResource* Resource = GetOutputResource(Output);
    if (!Resource || Step.SweepStartCm.ContainsNaN() || Step.SweepEndCm.ContainsNaN() ||
        !FMath::IsFinite(Step.DeltaSeconds) || Step.DeltaSeconds <= 0.0f || Step.DeltaSeconds > 0.1f ||
        !FMath::IsFinite(Step.RadiusCm) || Step.RadiusCm < 1e-8f || !FMath::IsFinite(Step.AccelerationCmPerSecondSquared) ||
        !FMath::IsFinite(Step.VelocityRetention) || !FMath::IsFinite(Step.MaxOffsetCm))
    {
        return;
    }

    ENQUEUE_RENDER_COMMAND(RiverlightFieldStep)([Resource, Step](FRHICommandListImmediate& RHICmdList)
    {
        FFieldState* Field = GFieldStates.Find(Resource);
        FRHITexture* Texture = GetOutputTexture(Resource);
        if (!Field || !Texture)
        {
            return;
        }

        const int32 NextIndex = 1 - Field->CurrentIndex;
        FRDGBuilder GraphBuilder(RHICmdList);
        FRDGBufferRef Spawns = GraphBuilder.RegisterExternalBuffer(Field->Spawns);
        FRDGBufferRef Input = GraphBuilder.RegisterExternalBuffer(Field->Particles[Field->CurrentIndex]);
        FRDGBufferRef Next = GraphBuilder.RegisterExternalBuffer(Field->Particles[NextIndex]);
        FRDGTextureRef OutputTexture = RegisterExternalTexture(GraphBuilder, Texture, TEXT("RiverlightField.Offsets"));

        FRiverlightFieldCS::FParameters* Parameters = GraphBuilder.AllocParameters<FRiverlightFieldCS::FParameters>();
        Parameters->ParticleCount = Field->ParticleCount;
        Parameters->OutputWidth = Texture->GetDesc().Extent.X;
        Parameters->SweepStartCm = Step.SweepStartCm;
        Parameters->SweepEndCm = Step.SweepEndCm;
        Parameters->DeltaSeconds = Step.DeltaSeconds;
        Parameters->RadiusCm = Step.RadiusCm;
        Parameters->AccelerationCmPerSecondSquared = Step.AccelerationCmPerSecondSquared;
        Parameters->VelocityRetention = FMath::Clamp(Step.VelocityRetention, 0.0f, 1.0f);
        Parameters->MaxOffsetCm = FMath::Max(0.0f, Step.MaxOffsetCm);
        Parameters->SpawnPositions = GraphBuilder.CreateSRV(Spawns);
        Parameters->InputParticles = GraphBuilder.CreateSRV(Input);
        Parameters->OutputParticles = GraphBuilder.CreateUAV(Next);
        Parameters->OutputOffsets = GraphBuilder.CreateUAV(OutputTexture);

        TShaderMapRef<FRiverlightFieldCS> Shader(GetGlobalShaderMap(GMaxRHIShaderPlatform));
        const FIntVector Groups(FMath::DivideAndRoundUp(Field->ParticleCount, ThreadsPerGroup), 1, 1);
        FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("RiverlightFieldStep"), Shader, Parameters, Groups);
        GraphBuilder.SetTextureAccessFinal(OutputTexture, ERHIAccess::SRVMask);
        GraphBuilder.Execute();
        Field->CurrentIndex = NextIndex;
    });
}

void FRiverlightFieldGpu::EnqueueRelease(UTextureRenderTarget2D* Output)
{
    if (FTextureRenderTargetResource* Resource = GetOutputResource(Output))
    {
        ENQUEUE_RENDER_COMMAND(RiverlightFieldRelease)([Resource](FRHICommandListImmediate&)
        {
            GFieldStates.Remove(Resource);
        });
    }
}

void FRiverlightFieldGpu::EnqueueReadback(UTextureRenderTarget2D* Output, TFunction<void(TArray<FVector4f>)> Completion)
{
    FTextureRenderTargetResource* Resource = GetOutputResource(Output);
    if (!Completion)
    {
        return;
    }
    if (!Resource)
    {
        Completion({});
        return;
    }

    const TSharedRef<FReadbackRequest, ESPMode::ThreadSafe> Request = MakeShared<FReadbackRequest, ESPMode::ThreadSafe>();
    Request->Completion = MoveTemp(Completion);
    ENQUEUE_RENDER_COMMAND(RiverlightFieldReadbackBegin)([Resource, Request](FRHICommandListImmediate& RHICmdList)
    {
        const FFieldState* Field = GFieldStates.Find(Resource);
        FRHITexture* Texture = GetOutputTexture(Resource);
        if (!Field || !Texture)
        {
            CompleteReadback(*Request);
            return;
        }

        Request->ParticleCount = Field->ParticleCount;
        Request->TextureWidth = Texture->GetDesc().Extent.X;
        Request->Readback = MakeUnique<FRHIGPUTextureReadback>(TEXT("RiverlightFieldReadback"));
        FRDGBuilder GraphBuilder(RHICmdList);
        FRDGTextureRef OutputTexture = RegisterExternalTexture(GraphBuilder, Texture, TEXT("RiverlightField.Offsets"));
        AddEnqueueCopyPass(GraphBuilder, Request->Readback.Get(), OutputTexture);
        GraphBuilder.SetTextureAccessFinal(OutputTexture, ERHIAccess::SRVMask);
        GraphBuilder.Execute();
        Request->Deadline = FPlatformTime::Seconds() + 8.0;
    });

    FTSTicker::GetCoreTicker().AddTicker(TEXT("RiverlightFieldReadback"), 0.0f, [Request](float)
    {
        if (Request->bFinished.Load())
        {
            return false;
        }
        if (!Request->bPollEnqueued.Exchange(true))
        {
            ENQUEUE_RENDER_COMMAND(RiverlightFieldReadbackPoll)([Request](FRHICommandListImmediate&)
            {
                Request->bPollEnqueued.Store(false);
                if (Request->bFinished.Load())
                {
                    return;
                }
                if (!Request->Readback->IsReady())
                {
                    if (FPlatformTime::Seconds() > Request->Deadline)
                    {
                        CompleteReadback(*Request);
                    }
                    return;
                }

                int32 RowPitch = 0;
                const FVector4f* Source = static_cast<const FVector4f*>(Request->Readback->Lock(RowPitch));
                TArray<FVector4f> Result;
                if (Source)
                {
                    Result.SetNumUninitialized(Request->ParticleCount);
                    for (int32 First = 0; First < Request->ParticleCount; First += Request->TextureWidth)
                    {
                        const int32 Count = FMath::Min(Request->TextureWidth, Request->ParticleCount - First);
                        FMemory::Memcpy(Result.GetData() + First, Source + (First / Request->TextureWidth) * RowPitch, Count * sizeof(FVector4f));
                    }
                    Request->Readback->Unlock();
                }
                CompleteReadback(*Request, MoveTemp(Result));
            });
        }
        return true;
    });
}

class FRiverlightFieldGpuModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RiverlightFieldGpu"));
        check(Plugin.IsValid());
        AddShaderSourceDirectoryMapping(TEXT("/Plugin/RiverlightFieldGpu"), FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders")));
    }

    virtual bool SupportsDynamicReloading() override
    {
        return false;
    }
};

IMPLEMENT_MODULE(FRiverlightFieldGpuModule, RiverlightFieldGpu);
