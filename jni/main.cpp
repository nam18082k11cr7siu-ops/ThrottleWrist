// ThrottleWrist - AML mod for GTA SA Android (32-bit, v2.00)
// While the player drives a bike and holds the throttle, the right wrist bends slightly
// (a gentle "V"), fingers keep gripping. Release the throttle and it eases back.
#include <mod/amlmod.h>
#include <aml-psdk/game_sa/entity/PlayerPed.h>
#include <aml-psdk/game_sa/entity/Vehicle.h>
#include <aml-psdk/game_sa/anim/AnimBlendClumpData.h>
#include "throttle_logic.h"

MYMOD(net.throttlewrist.mod, Throttle Wrist, 1.0, ThrottleWrist)

#define BONE_R_HAND   24
#define BONE_R_FINGER 25

static const char* kDir[] = {
    "/storage/emulated/0/Android/data/com.rockstargames.gtasa/files/",
    "/sdcard/Android/data/com.rockstargames.gtasa/files/",
};

static TWConfig g_cfg;
static TWBlend  g_blend;
static void (*g_origUpdateAnims)(RpClump*, float, bool) = NULL;
static char g_logPath[160] = "";
static bool g_loggedFirst = false;

static void Log(const char* msg)
{
    if(!g_logPath[0]) return;
    FILE* f = fopen(g_logPath, "a");
    if(!f) return;
    fprintf(f, "%s\n", msg);
    fclose(f);
}

static void ApplyWrist(RpClump* clump, float dt)
{
    if(!g_cfg.enabled) return;
    CPlayerPed* player = FindPlayerPed(-1);
    if(!player || player->m_pRwClump != clump) return;

    CVehicle* veh = FindPlayerVehicle(-1, false);
    bool active = veh && veh->IsBike() && veh->m_pDriver == player && veh->m_fGasPedal > 0.05f;
    float k = g_blend.Update(active, dt, g_cfg);
    if(k <= 0.0f) return;
    if(!RpAnimBlendClumpIsInitialized(clump)) return;

    AnimBlendFrameData* hand = RpAnimBlendClumpFindBone(clump, BONE_R_HAND);
    if(!hand || !hand->m_pStdKeyFrame) return;
    AnimBlendFrameData* fing = RpAnimBlendClumpFindBone(clump, BONE_R_FINGER);
    bool haveFinger = fing && fing->m_pStdKeyFrame;

    RtQuat* qh = &hand->m_pStdKeyFrame->q;
    TWQuat H = { qh->imag.x, qh->imag.y, qh->imag.z, qh->real };
    TWQuat F = { 0, 0, 0, 1 };
    RtQuat* qf = NULL;
    if(haveFinger)
    {
        qf = &fing->m_pStdKeyFrame->q;
        F = { qf->imag.x, qf->imag.y, qf->imag.z, qf->real };
    }

    TWQuat Hn, Fn;
    TWCompute(H, F, g_cfg.angle * k, g_cfg.mode, g_cfg.fingerHold != 0 && haveFinger, Hn, Fn);

    qh->imag.x = Hn.x; qh->imag.y = Hn.y; qh->imag.z = Hn.z; qh->real = Hn.w;
    if(qf) { qf->imag.x = Fn.x; qf->imag.y = Fn.y; qf->imag.z = Fn.z; qf->real = Fn.w; }

    player->bUpdateMatricesRequired = 1;   // make the game rebuild the bone matrices this frame

    if(!g_loggedFirst) { g_loggedFirst = true; Log("first wrist bend applied while riding"); }
}

static void Hook_UpdateAnimations(RpClump* clump, float timeStep, bool onScreen)
{
    g_origUpdateAnims(clump, timeStep, onScreen);   // let the game animate first
    ApplyWrist(clump, timeStep);                    // then bend the wrist on top
}

ON_MOD_LOAD()
{
    for(const char* dir : kDir)
    {
        char p[200];
        snprintf(p, sizeof(p), "%sthrottle_wrist.txt", dir);
        if(TWLoadConfig(g_cfg, p))
        {
            snprintf(g_logPath, sizeof(g_logPath), "%sthrottle_wrist.log", dir);
            break;
        }
    }
    if(!g_logPath[0]) snprintf(g_logPath, sizeof(g_logPath), "%sthrottle_wrist.log", kDir[0]);

    void* addr = GetMainLibrarySymbol("_Z32RpAnimBlendClumpUpdateAnimationsP7RpClumpfb");
    void* trampoline = NULL;
    if(addr && aml->Hook(addr, (void*)Hook_UpdateAnimations, &trampoline) && trampoline)
    {
        g_origUpdateAnims = (void(*)(RpClump*, float, bool))trampoline;
        char msg[96];
        snprintf(msg, sizeof(msg), "hook installed (angle=%.1f mode=%d finger_hold=%d)", g_cfg.angle, g_cfg.mode, g_cfg.fingerHold);
        Log(msg);
    }
    else Log("FAILED to hook RpAnimBlendClumpUpdateAnimations");
}
