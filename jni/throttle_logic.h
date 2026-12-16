// Pure logic for ThrottleWrist (no game / psdk dependencies, so it can be unit-tested on a PC).
#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

struct TWQuat { float x, y, z, w; };

inline TWQuat TWMul(const TWQuat& a, const TWQuat& b)   // Hamilton product a * b
{
    return {
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z };
}
inline TWQuat TWConj(const TWQuat& q) { return { -q.x, -q.y, -q.z, q.w }; }
inline TWQuat TWNorm(const TWQuat& q)
{
    float m = sqrtf(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
    if(m < 1e-6f) return { 0, 0, 0, 1 };
    return { q.x/m, q.y/m, q.z/m, q.w/m };
}
// Rotation about the bone hinge axis (Z), the same axis the elbow uses.
inline TWQuat TWHinge(float angleDeg)
{
    float h = angleDeg * 0.5f * 3.14159265f / 180.0f;
    return { 0, 0, sinf(h), cosf(h) };
}

struct TWConfig
{
    float angle      = 14.0f;  // wrist bend in degrees; flip the sign to flip the direction
    int   mode       = 1;      // 1 or 0: quaternion composition order (try the other one if the bend looks wrong)
    int   fingerHold = 1;      // 1: fingers keep gripping, 0: fingers follow the hand
    float rise       = 0.10f;  // seconds to reach full bend when throttle is pressed
    float fall       = 0.15f;  // seconds to return when throttle is released
    int   enabled    = 1;
};

inline bool TWKeyIs(const char* a, const char* b)   // case-insensitive compare
{
    for(; *a && *b; ++a, ++b) if(tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return *a == *b;
}

// Reads simple "key=value" lines. Works for .ini ([sections] and ;/# comments are ignored) and plain .txt.
inline bool TWLoadConfig(TWConfig& c, const char* path)
{
    FILE* f = fopen(path, "r");
    if(!f) return false;
    char line[160];
    while(fgets(line, sizeof(line), f))
    {
        char* s = line;
        while(*s == ' ' || *s == '\t') ++s;
        if(*s == 0 || *s == '#' || *s == ';' || *s == '[' || *s == '\n' || *s == '\r') continue;
        char* eq = strchr(s, '=');
        if(!eq) continue;
        *eq = 0;
        for(char* e = eq - 1; e >= s && (*e == ' ' || *e == '\t'); --e) *e = 0;
        float v = (float)atof(eq + 1);
        if(TWKeyIs(s, "angle")) c.angle = v;
        else if(TWKeyIs(s, "mode")) c.mode = (int)v;
        else if(TWKeyIs(s, "finger_hold")) c.fingerHold = (int)v;
        else if(TWKeyIs(s, "rise")) c.rise = v > 0.01f ? v : 0.01f;
        else if(TWKeyIs(s, "fall")) c.fall = v > 0.01f ? v : 0.01f;
        else if(TWKeyIs(s, "enabled")) c.enabled = (int)v;
    }
    fclose(f);
    return true;
}

// 0..1 smooth blend toward the throttle state.
struct TWBlend
{
    float v = 0.0f;
    float Update(bool active, float dt, const TWConfig& c)
    {
        if(dt < 0.0f) dt = 0.0f;
        if(dt > 0.1f) dt = 0.1f;
        v += active ? dt / c.rise : -dt / c.fall;
        if(v < 0.0f) v = 0.0f;
        if(v > 1.0f) v = 1.0f;
        return v * v * (3.0f - 2.0f * v);   // smoothstep
    }
};

// H = current R Hand keyframe, F = current R Finger keyframe.
// Produces the bent hand Hn and the finger Fn that keeps the fingers in place in world space.
inline void TWCompute(const TWQuat& H, const TWQuat& F, float angleDeg, int mode, bool hold,
                      TWQuat& Hn, TWQuat& Fn)
{
    TWQuat R = TWHinge(angleDeg), Ri = TWConj(R), Hi = TWConj(H);
    if(mode == 1)
    {
        Hn = TWNorm(TWMul(H, R));
        Fn = hold ? TWNorm(TWMul(TWMul(TWMul(F, H), Ri), Hi)) : F;
    }
    else
    {
        Hn = TWNorm(TWMul(R, H));
        Fn = hold ? TWNorm(TWMul(TWMul(TWMul(Hi, Ri), H), F)) : F;
    }
}
