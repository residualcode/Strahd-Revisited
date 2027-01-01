/* Transient world-space light events. The renderer never advances combat
   or samples its random stream. Durations are in simulation seconds. */
typedef struct {
    uint32_t colour;
    float flight, peak, radius, attack, sustain, decay, variation;
    bool directional;
} Radiance;
static Radiance radiance(unsigned spell) {
    switch (spell) {
    case SPELL_LIGHTNING: return (Radiance){0xa6ceff,1.52,2.4,2.6,.012,.04,.18,.14,false};
    case SPELL_FIREBALL: return (Radiance){0xff6826,1.22,2.65,3,.04,.10,.65,.06,false};
    case SPELL_MAGIC_MISSILE: return (Radiance){0xc08aff,.64,.92,1.48,.018,.03,.19,.04,false};
    case SPELL_FLAME_STRIKE: return (Radiance){0xffad48,0,2.54,2.45,.07,.07,.38,.07,false};
    case SPELL_BURNING_HANDS: case SPELL_SCORCHER:
        return (Radiance){0xff912d,0,1.93,2.85,.06,.12,.34,.12,true};
    case SPELL_CONE_COLD: return (Radiance){0xb8edff,1.45,1.83,2.7,.03,.06,.27,.03,true};
    case SPELL_ICE_STORM: case SPELL_FREEZING_SPHERE: case SPELL_ICE_KNIFE:
        return (Radiance){0x8ddaff,.74,1.48,2.3,.04,.10,.34,.04,false};
    case SPELL_FLAME_ARROW: case SPELL_FLAME_BLADE:
        return (Radiance){0xff8139,.88,1.12,1.9,.04,.07,.33,.09,false};
    case SPELL_TURN: case SPELL_NEGATIVE_PLANE: case SPELL_RAISE_DEAD:
        return (Radiance){0xffe6a8,0,1.38,2.38,.05,.05,.35,0,false};
    case SPELL_CURE_LIGHT: case SPELL_CURE_SERIOUS: case SPELL_CURE_CRITICAL:
    case SPELL_HEAL: case SPELL_LAY_HANDS: case SPELL_BLESS: case SPELL_PRAYER:
    case SPELL_AID: case SPELL_LIGHT: case SPELL_PRIEST_LIGHT:
        return (Radiance){0xffcb71,0,.82,1.85,.12,.04,.42,0,false};
    default: return (Radiance){0};
    }
}
enum { WEAVE_PULSES=8 };
typedef struct {
    float x,y,dx,dy,age,gain;
    unsigned spell;
} LightPulse;
typedef struct { LightPulse pulse[WEAVE_PULSES]; unsigned count; } Weave;

