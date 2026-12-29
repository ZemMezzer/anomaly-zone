#pragma once

// Angular offsets in camera space (right, up). Never feed the offset back
// into mouse look. Sample once per view update for both the sight and ray.
struct WeaponRecoil
{
    struct Offset { float x = 0.f, y = 0.f; };
    static constexpr float defaultCameraShare = .15f;
    float cameraShare = defaultCameraShare;
    Offset view;
    Offset camera() const
    {
        return {view.x * cameraShare, view.y * cameraShare};
    }
    Offset barrel() const
    {
        return {view.x * (1.f - cameraShare), view.y * (1.f - cameraShare)};
    }

    static void tilt(Fvector& dir, Fvector& up, float x, float y)
    {
        Fvector right;
        right.crossproduct(up, dir).normalize_safe();
        dir.mad(right, x).mad(up, y).normalize_safe();
        up.crossproduct(dir, right).normalize_safe();
    }

    void update(u32 now)
    {
        if (!count) return;
        const u32 age = now - last;
        if (age >= 80 + recovery)
        {
            *this = WeaponRecoil{};
            return;
        }
        const float attack = smooth(_min(age / 36.f, 1.f));
        const float t = age <= 80 ? 0.f : float(age - 80) / float(recovery);
        const float remaining = 1.f - smooth(t);
        view.x = (start.x + (target.x - start.x) * attack) * remaining;
        view.y = (start.y + (target.y - start.y) * attack) * remaining;
    }

    void kick(u32 now, LPCSTR section, const CameraRecoil& cam, float base, float increment,
        float handling, u32 seed)
    {
        update(now);
        start = view;
        if (!count || now - last > 260)
        {
            count = 0;
            pattern = 2166136261u;
            for (auto p = section; *p; ++p)
                pattern = (pattern ^ u8(*p)) * 16777619u;
            noise = pattern ^ seed ^ now;
        }
        last = now;
        ++count;
        const float cap = float(6 + pattern % 4);
        const float n = float(count - 1);
        const float strength = _max(0.f, base + increment * _min(n, cap - 1.f)) * handling;
        const float ceiling = _min(cam.MaxAngleVert, _min(deg2rad(9.f),
            (base + .5f * increment * (cap - 1.f)) * handling * cap * .82f));
        const float climb = strength * (1.f + .2f * randomSigned());
        // Keep a little vertical variation at the plateau without unlimited climb.
        target.y = _max(0.f, _min(start.y + climb, ceiling - .18f * climb * randomSigned()));
        const float phase = float((pattern >> 8) % 628) * .01f;
        const float swing = sinf(n * .51f + phase) * .68f + sinf(n * .23f + phase) * .32f;
        const float width = _min(cam.MaxAngleHorz, _min(deg2rad(4.f),
            (_abs(cam.StepAngleHorz) + base * .35f) * handling * _min(.35f + n * .43f, 4.f)));
        target.x = width * (.8f * swing + .2f * randomSigned());
        recovery = 300 + u32(200.f * _min(1.f, _max(n / cap, strength / deg2rad(4.f))));
    }

private:
    static float smooth(float t) { return t * t * (3.f - 2.f * t); }
    float randomSigned()
    {
        noise = noise * 1664525u + 1013904223u;
        return float(noise >> 8) / 8388608.f - 1.f;
    }
    Offset start, target;
    u32 last = 0, count = 0, pattern = 0, noise = 0, recovery = 0;
};
