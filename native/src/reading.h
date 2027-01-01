/* Included by main.c. Enhanced panels use the same licensed glyphs as
   dialogue. Measure first, then sample coverage at one uniform scale. */
#include "dialogue_serif.h"

static int reading_width(const char *s, int height) {
    int w=0;
    for (;*s;++s) {
        unsigned c=(unsigned char)*s;
        w+=dialogue_glyphs[(c>=32 && c<127 ? c : '?')-32].advance;
    }
    return (w*height+21)/22;
}

static void reading(App *a,int x,int y,int width,int height,int align,const char *s,uint32_t color) {
    if (width<=0 || !*s) return;
    int h=height;
    while (h>14 && reading_width(s,h)>width) --h;
    int span=reading_width(s,h), start=x;
    if (span<width) start+=(width-span)*align/2;
    y+=(height-h)/2;
    int pen=0;
    for (;*s;++s) {
        unsigned c=(unsigned char)*s;
        const DialogueGlyph *g=dialogue_glyphs+((c>=32 && c<127 ? c : '?')-32);
        int left=start+((pen+g->left)*h+11)/22;
        int top=y+(g->top*h+11)/22;
        int w=(g->width*h+11)/22, rows=(g->height*h+11)/22;
        pen+=g->advance;
        if (left+w>x+width) break;
        if (top<0 || top+rows>SCREEN_H || left<0 || left+w>SCREEN_W) continue;
        const uint8_t *alpha=dialogue_alpha+g->offset;
        for (int j=0;j<rows;++j) {
            int v=(j*256+128)*g->height/rows-128;
            if (v<0) v=0;
            int row=v>>8, next=row+1<g->height ? row+1 : row, fy=v&255;
            for (int i=0;i<w;++i) {
                int u=(i*256+128)*g->width/w-128;
                if (u<0) u=0;
                int col=u>>8, right=col+1<g->width ? col+1 : col, fx=u&255;
                const uint8_t *p=alpha+row*g->width,*q=alpha+next*g->width;
                int blend=((p[col]*(256-fx)+p[right]*fx)*(256-fy)
                         +(q[col]*(256-fx)+q[right]*fx)*fy+32768)>>16;
                if (!blend) continue;
                uint32_t *dst=a->frame+(top+j)*SCREEN_W+left+i, out=0xff000000u;
                for (int shift=0;shift<=16;shift+=8)
                    out|=((((color>>shift)&255)*blend+((*dst>>shift)&255)*(255-blend)+127)/255)<<shift;
                *dst=out;
            }
        }
    }
}

static void reading_lines(App *a,int x,int y,int width,int height,int lines,const char *s,uint32_t ink) {
    while (*s && lines>0) {
        char buf[192];
        snprintf(buf,sizeof buf,"%.191s",s);
        size_t n=strlen(buf);
        while (lines>1 && n && reading_width(buf,height)>width) {
            char *space=strrchr(buf,' ');
            if (!space) break;
            *space=0;
            n=(size_t)(space-buf);
        }
        reading(a,x,y,width,height,0,buf,ink);
        s+=n;
        while (*s==' ') ++s;
        y+=height+3;
        --lines;
    }
}

static void inventory_title(const GameData *game,int type,bool known,char out[41]) {
    const uint8_t *d=campaign_item(game,(unsigned)type);
    if (!d) { strcpy(out,"Empty slot"); return; }
    if (!known && type!=166 && campaign_magical_item(game,type)) {
        /* A shared mundane name may be shown without the enchantment. */
        for (unsigned i=0;i<game->object_definitions.count;++i) {
            const uint8_t *base=campaign_item(game,i);
            if (base[47]==d[47] && !strncmp((const char *)base,(const char *)d,40)
                && !campaign_magical_item(game,i)) {
                campaign_item_name(game,i,out);
                return;
            }
        }
        static const char *const kind[]={"item","container","shield","helm","armour","ring",
            "gloves","accessory","robe","weapon","weapon","weapon","item","weapon","scroll"};
        snprintf(out,41,"Unidentified %s",d[47]<SDL_arraysize(kind) ? kind[d[47]] : "item");
        return;
    }
    campaign_item_name(game,(unsigned)type,out);
}

#include "item_notes.h"

static bool lock_tool(const GameData *game,int item) {
    if (item<0) return false;
    const uint8_t *d=campaign_item(game,(unsigned)item);
    return d && (item==50 || item==110 || d[47]==12 ||
        (campaign_container_index(game,item)>=0 && game->original.container_kind[d[0x31]]==5));
}

static bool carrying_key(const App *a) {
    return a->profile==PROFILE_ENHANCED && a->campaign.active &&
           lock_tool(&a->game,(int)a->campaign.cursor_item-1);
}

static bool carry_tool(const App *a) {
    if (a->profile!=PROFILE_ENHANCED || (a->open_container && !a->drag.active)
        || a->campaign.cursor_item) return false;
    int item=a->drag.active ? a->drag.item : a->item_selected ?
        a->campaign.party[a->selected_member].inventory[a->selected_slot] : -1;
    return lock_tool(&a->game,item);
}

static const char *warrior_power_status(CampaignCast state) {
    return state==CAST_OK ? "ready" : state==CAST_RECOVERING ? "wait" :
           state==CAST_UNPREPARED ? "used" : "unavailable";
}

static void pack_readout(App *a,const Campaign *party,int member,int slot,bool sheet) {
    const uint32_t ink=0xffffecd0u,gold=0xffffd689u;
    const CampaignMember *pc=&party->party[a->inventory_member];
    char s[120];
    if (slot>=0) item_panel(a,party,party->party+member,slot);
    else {
        reading(a,538,99,376,27,1,pc->name,gold);
        box(a,559,132,334,1,0xffbb8756u);
        snprintf(s,sizeof s,"HP %d / %d      Armour class %d",pc->hp,pc->max_hp,shown_ac(a,campaign_current_ac(party,&a->game,pc)));
        reading(a,540,141,372,21,1,s,ink);
        if (sheet) {
            ArmorParts ap;
            campaign_defense(party,&a->game,pc,&ap);
            bool unknown=false;
            for (unsigned slot=PACK_SLOTS;slot<CAMPAIGN_SLOTS;slot++) {
                int id=pc->inventory[slot];
                if (id>=0 && !(pc->identified&(1u<<slot)) && campaign_item(&a->game,id)
                    && campaign_magical_item(&a->game,id)) unknown=true;
            }
            bool asc=ascending_display(a);
            if (asc) snprintf(s,sizeof s,"Base attack %+d   STR hit %+d   Damage %+d",
                     base_attack((int)campaign_effective_thac0(&a->game,pc)),campaign_strength_attack(&a->game,pc),campaign_strength_damage(&a->game,pc));
            else snprintf(s,sizeof s,"Base THAC0 %u    STR hit %+d    Damage %+d",
                     campaign_effective_thac0(&a->game,pc),campaign_strength_attack(&a->game,pc),campaign_strength_damage(&a->game,pc));
            reading(a,540,173,372,19,0,s,ink);
            for (unsigned h=0;h<2;++h) {
                CampaignHand at=campaign_hand(&a->game,pc,h);
                const char *side=h ? "Left" : "Right";
                int y=204+80*h;
                int id=pc->inventory[HAND_RIGHT+h];
                CombatMath math;
                int target=campaign_melee_preview(party,&a->game,pc,at,&math);
                if (!at.usable && campaign_can_act(pc) && (campaign_hand_mask(&a->game,pc)&(1u<<h))
                    && campaign_projectile(id))
                    snprintf(s,sizeof s,"%s    Ranged    Hit on contact, no d20",side);
                else if (!at.usable) snprintf(s,sizeof s,"%s    No available melee attack",side);
                else if (unknown) snprintf(s,sizeof s,"%s    Identify equipment for details",side);
                else if (asc) snprintf(s,sizeof s,"%s attack %+d   Magic %+d   Load %+d",side,
                    attack_total(0,math.bonus,target,0),-math.weapon,-math.load);
                else if (math.weapon<0) snprintf(s,sizeof s,"%s   THAC0 %d   Magic hit +%d   Load %+d",side,target,-math.weapon,math.load);
                else snprintf(s,sizeof s,"%s   THAC0 %d   Weapon cost %d   Load %+d",side,target,math.weapon,math.load);
                reading(a,540,y,372,19,0,s,gold);
                if (!at.usable || unknown) continue;
                int lo=(int)(at.dice*(1+at.per_die))+at.strength_damage;
                int hi=(int)(at.dice*(at.sides+at.per_die))+at.strength_damage;
                int magic=campaign_magic_damage(&a->game,id);
                lo+=magic; hi+=magic;
                if (magic) snprintf(s,sizeof s,"%ud%u   Magic +%d   %d-%d total    %.2f s",at.dice,at.sides,
                    magic,lo<1?1:lo,hi<1?1:hi,at.recovery*CAMPAIGN_TICK_SECONDS);
                else if(id==HAND_HARM) snprintf(s,sizeof s,"Harm leaves 0-3 HP");
                else snprintf(s,sizeof s,"%ud%u  %+d each    %d-%d damage    %.2f s",at.dice,at.sides,
                    (int)at.per_die,lo<1?1:lo,hi<1?1:hi,at.recovery*CAMPAIGN_TICK_SECONDS);
                reading(a,540,y+23,372,18,0,s,ink);
                snprintf(s,sizeof s,asc ? "Die bonus %+d included   Ready in %.2f s" : "Roll %+d    Ready in %.2f s",math.bonus,
                    pc->hand_ready[h]>party->combat_tick?(pc->hand_ready[h]-party->combat_tick)*CAMPAIGN_TICK_SECONDS:0.);
                if (math.focus)
                    snprintf(s,sizeof s,"%s +1 hit incl.   Roll %+d   Ready %.2f s",
                        math.focus==FOCUS_FIGHTER ? "Fighter" : "Ranger",math.bonus,
                        pc->hand_ready[h]>party->combat_tick?(pc->hand_ready[h]-party->combat_tick)*CAMPAIGN_TICK_SECONDS:0.);
                reading(a,540,y+44,372,17,0,s,ink);
            }
            box(a,540,362,372,1,0xffbb8756u);
            if (asc) {
                ap.dex=protection_change(ap.dex); ap.load=protection_change(ap.load);
                ap.body=protection_change(ap.body); ap.head=protection_change(ap.head);
                ap.hands=protection_change(ap.hands); ap.ring=protection_change(ap.ring);
                ap.effects=protection_change(ap.effects);
            }
            snprintf(s,sizeof s,"Base AC %d    Dexterity %+d    Load %+d",shown_ac(a,pc->base_armor_class),ap.dex,ap.load);
            reading(a,540,374,372,19,0,s,gold);
            if (!unknown) {
                snprintf(s,sizeof s,"Body and wrist %+d    Head %+d    Hands %+d",ap.body,ap.head,ap.hands);
                reading(a,540,400,372,18,0,s,ink);
                snprintf(s,sizeof s,"Ring %+d    Temporary effects %+d",ap.ring,ap.effects);
                reading(a,540,425,372,18,0,s,ink);
            }
            if (a->game.improved_equipment && gp_requires_improved(pc))
                reading(a,540,444,372,17,0,"Heavy armour blocks inspection. Picks still work.",gold);
            reading(a,540,461,372,17,0,asc ? "Higher AC and attack are better." : "Lower THAC0 is better. Costs raise THAC0.",ink);
            if (a->game.expanded_warrior && pc->classes[0]==1) {
                unsigned who=a->inventory_member;
                snprintf(s,sizeof s,"Lay on Hands %s (max %u)   Turn %s",
                    warrior_power_status(campaign_spell_status(&a->game,party,who,SPELL_LAY_HANDS)),
                    2u*pc->levels[0],warrior_power_status(campaign_spell_status(&a->game,party,who,SPELL_TURN)));
                reading(a,540,485,372,17,0,s,gold);
            } else reading(a,540,485,372,17,0,asc ? "Hand totals include STR and die bonuses." : "STR hit lowers THAC0. Roll adds to d20.",ink);
            reading(a,540,506,372,16,1,"C    Return to equipment",gold);
            return;
        } else {
            reading(a,540,186,372,21,0,"Hover to inspect. Right-click to equip.",ink);
            reading(a,540,219,372,20,0,"Drag onto a container to store an item.",ink);
            reading(a,540,250,372,20,0,"Select a container and press Enter to open.",ink);
        }
    }
    box(a,540,294,372,1,0xffbb8756u);
    bool containers=false;
    for (unsigned i=0;i<CAMP_CONTAINERS;++i) {
        int type=campaign_camp_container(party,&a->game,i);
        if (type<0) continue;
        containers=true;
        char name[41];
        campaign_item_name(&a->game,type,name);
        snprintf(s,sizeof s,"%u    Open %s",i+1,name);
        reading(a,540,307+30*i,372,19,0,s,gold);
    }
    if (!containers && slot>=0) {
        const CampaignMember *owner=&party->party[member];
        int id=owner->inventory[slot];
        const uint8_t *d=campaign_item(&a->game,(unsigned)id);
        bool hidden=d && !(owner->identified & (1u<<slot)) && campaign_magical_item(&a->game,id) && id!=166;
        const char *first="Drag between slots to move or swap.";
        const char *second="Drag onto a container to store an item.";
        if (hidden) {
            first="Detect Magic shows only an aura.";
            second="Improved Identify reveals the properties.";
        } else if (campaign_scroll_spell(&a->game,id)>=0) {
            first=campaign_mage_scroll(id) ? "Click or drag onto the mage spellbook." :
                                             "A cleric scroll cannot be copied into a book.";
            second="Z uses the right hand. X uses the left.";
        } else if (d && d[47]>=9 && d[47]<=11 && id!=46 && id!=47 && id!=87 && id!=89) {
            first="Base damage is the same for all foe sizes.";
            second="C shows damage with Strength applied.";
        } else if (campaign_document(id) || id==53) {
            first="Next turns the page. Continue closes it.";
            second="Clicking the text leaves the page open.";
        } else if (d && d[47]>=2 && d[47]<=11) {
            first="Right-click a packed item to equip.";
            second="Drag to a backpack slot to unequip.";
        }
        reading(a,540,316,372,19,0,first,ink);
        reading(a,540,346,372,19,0,second,ink);
    }
    if (!a->drag.active && a->message_time>0)
        reading_lines(a,540,396,372,16,2,a->message,gold);
    else if (party->cursor_item) {
        char title[41];
        inventory_title(&a->game,party->cursor_item-1,party->cursor_identified,title);
        snprintf(s,sizeof s,"On cursor    %s",title);
        reading(a,540,400,372,18,0,s,gold);
    } else reading(a,540,400,372,18,0,"C   Statistics       U   Use held item",ink);
    if (!a->drag.active) reading(a,540,436,372,18,0,
        a->item_selected ? "G   Drop selected item" :
        campaign_size(party)>2 || party->waiting_mask ? "D   Companions  /  Dismiss" : "O   Swap front pair",gold);
    reading(a,540,466,372,17,0,campaign_size(party)>2 ? "F keys   Swap places      PgUp / PgDn   Party" :
        "Click to select, then click a destination.",ink);
    reading(a,540,495,372,18,1,carry_tool(a) ? "Carry to lock    /    Click, drop or I" :
        a->item_selected ? "I   Carry item into adventure   /   Esc   Cancel" :
        "I  /  Esc     Return to adventure",gold);
}
