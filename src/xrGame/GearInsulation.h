#pragma once

// Percent remaining, including partial ticks. A negative value means no such
// layer in this item recipe; in that case the original engine rules apply.
struct GearInsulation
{
    float remaining[3] = {-1.f, -1.f, -1.f};
    bool dirty = false;

    static int Index(ALife::EHitType type)
    {
        switch (type)
        {
        case ALife::eHitTypeChemicalBurn: return 0;
        case ALife::eHitTypeShock: return 1;
        case ALife::eHitTypeRadiation: return 2;
        default: return -1;
        }
    }

    float Factor(ALife::EHitType type, float fallback) const
    {
        const int i = Index(type);
        return i < 0 || remaining[i] < 0.f ? fallback : (remaining[i] > 0.f ? 1.f : 0.f);
    }

    float Wear(ALife::EHitType type, float power, float immunity, float trait)
    {
        switch (type)
        {
        case ALife::eHitTypeFireWound:
        case ALife::eHitTypeBurn:
        case ALife::eHitTypeLightBurn:
        case ALife::eHitTypeChemicalBurn:
        case ALife::eHitTypeShock:
        case ALife::eHitTypeExplosion:
        case ALife::eHitTypeStrike:
            break;
        default:
            return immunity;
        }
        // Legacy gear can have zero electrical wear. Keep a small amount
        // for the player's textiles and insulation on damaging exposures.
        if (immunity <= 0.f)
            immunity = 0.01f;
        const float loss = power * immunity * trait * 100.f;
        if (loss <= 0.f)
            return immunity;
        for (float& layer : remaining)
        {
            if (layer <= 0.f)
                continue;
            layer = _max(0.f, layer - loss);
            dirty = true;
        }
        return immunity;
    }
};
