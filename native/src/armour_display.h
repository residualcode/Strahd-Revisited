/* Presentation only. Validated class levels are 1..20. CombatMath has
   signed int fields, including the sign-extended original NPC defence.
   A delta reverses direction without translating the origin. */
static inline int ascending_ac(int original) { return 20-original; }
static inline int base_attack(int thac) { return 20-thac; }
static inline int protection_change(int adjustment) { return -adjustment; }
static inline int attack_total(int natural,int die_bonus,int required,int defence) {
    return natural+die_bonus-required+ascending_ac(defence);
}
