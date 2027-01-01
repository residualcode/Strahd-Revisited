/* Explicit, fail-closed list for the shared Strahd melee handler.
   Dedicated scripts, wildlife, bats, the crypt gate and quest actors
   keep their own movement. Single-facing Pyres use the same stride. */
static bool hunt_eligible(unsigned level,unsigned type,const NpcActor *n) {
    if (!n->def.supported || n->pacified || n->disposition!=NPC_HOSTILE || n->hp<=0) return false;
    switch (type) {
    case 1: return level!=12;
    case 0: case 2: case NPC_PYRE: case 4: case 5: case NPC_HELLHOUND:
    case 10: case 11: case 12: case 13: case 14: case 16: case 17:
    case 19: case 20: case NPC_WEREWOLF: case 22: case 23: case 25:
    case 26: case 27: case 28: case 29: case NPC_WIGHT: case 31: case 32:
        return true;
    default: return false;
    }
}
