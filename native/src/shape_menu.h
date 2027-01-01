#include "nature_lore.h"

static unsigned keeper_index(const App *a,unsigned first) {
    unsigned n=campaign_size(&a->campaign);
    for (unsigned j=0;j<n;j++)
        if (druid(a->campaign.party+(first+j)%n)) return (first+j)%n;
    return n;
}

static const char *shape_block(const App *a,const CampaignMember *pc,unsigned form) {
    if (form<1 || form>ADDER_SHAPE || !druid(pc)) return "NO SUCH FORM";
    if (pc->form) return "RETURN FIRST";
    if (pc->levels[0]<7) return "LEVEL 7";
    if (!campaign_participates(pc)) return "CANNOT ACT";
    if (pc->spent_forms&(1u<<(form-1))) return "SPENT";
    if (a->campaign.cursor_item || a->item_selected) return "STOW ITEM";
    if (a->shot.type || a->bolt_count) return "IN FLIGHT";
    if (a->pending_spell || a->wand_slot || pc->magic_until[0] || pc->magic_until[1]) return "MAGIC ACTIVE";
    if (pc->hand_ready[0]>a->campaign.combat_tick || pc->hand_ready[1]>a->campaign.combat_tick) return "RECOVERING";
    return NULL;
}

static void keeper_action(App *a,unsigned action) {
    Campaign *party=&a->campaign;
    unsigned index=keeper_index(a,a->inventory_member);
    if (index>=campaign_size(party)) return;
    CampaignMember *pc=party->party+index;
    if (action==6) { nature_lore(a,pc); return; }
    if (action==0) { a->shape_menu=!a->shape_menu; return; }
    if (!a->shape_menu) return;
    if (action==5) { a->inventory_member=keeper_index(a,index+1); return; }
    if (action==4) {
        if (!pc->form) { say(a,"ALREADY IN NORMAL FORM"); return; }
        pc->form=0;
        record_event(a,LOG_INFO,"%.16s returns to normal.",pc->name);
        say(a,"RETURNED TO NORMAL");
    } else {
        const char *reason=shape_block(a,pc,action);
        if (reason) { say(a,reason); return; }
        int missing=pc->max_hp-pc->hp;
        unsigned roll=missing>0 ? campaign_roll(party,1,6,0,0) : 0;
        unsigned gain=missing>0 ? (uint64_t)missing*roll/10 : 0;
        pc->hp+=(int)gain;
        pc->form=(uint8_t)action;
        pc->spent_forms|=1u<<(action-1);
        pc->hand_ready[0]=pc->hand_ready[1]=party->combat_tick+18;
        char notice[96];
        snprintf(notice,sizeof notice,"%.16s / %s   +%u HP   Z TO STRIKE",pc->name,shape_name(action),gain);
        say(a,notice);
        CombatEvent *event=record_event(a,LOG_INFO,"%s",notice);
        if (roll) explain(event,0,"Missing %d x d6 [%u] / 10 = %u HP",missing,roll,gain);
    }
    a->inventory_member=index;
    a->shape_menu=false;
}

enum { SHAPE_X=112, SHAPE_Y=44, SHAPE_W=354, SHAPE_H=26 };
static void keeper_panel(App *a) {
    unsigned i=keeper_index(a,a->inventory_member);
    if (i>=campaign_size(&a->campaign)) return;
    const CampaignMember *pc=a->campaign.party+i;
    char line[64];
    box(a,SHAPE_X,SHAPE_Y,SHAPE_W,SHAPE_H,0xff15221cu);
    label(a,SHAPE_X+8,SHAPE_Y+6,"H SHAPECHANGE",2,0xffffda85u);
    label(a,SHAPE_X+184,SHAPE_Y+6,"K NATURE LORE",2,0xffe6eed1u);
    if (!a->shape_menu) return;
    for (int row=0;row<6;row++) {
        int y=SHAPE_Y+(row+1)*SHAPE_H;
        bool dim=false;
        if (!row) snprintf(line,sizeof line,"%.12s  /  %s",pc->name,shape_name(pc->form));
        else if (row<4) {
            const char *why=shape_block(a,pc,row);
            dim=why!=NULL;
            snprintf(line,sizeof line,"%d %-6s  %s",row,shape_name(row),why ? why : "1 USE");
        } else if (row==4) {
            dim=!pc->form;
            snprintf(line,sizeof line,"4 RETURN%s",dim ? "    NORMAL" : "");
        } else snprintf(line,sizeof line,"5 NEXT DRUID");
        box(a,SHAPE_X,y,SHAPE_W,SHAPE_H,row%2 ? 0xff15221cu : 0xff26362du);
        label(a,SHAPE_X+8,y+5,line,2,dim ? 0xffb3b69cu : 0xffffe6afu);
    }
}

static bool keeper_click(App *a,float x,float y) {
    if (x<SHAPE_X || x>=SHAPE_X+SHAPE_W || y<SHAPE_Y || y>=SHAPE_Y+(a->shape_menu ? 7 : 1)*SHAPE_H) return false;
    unsigned row=(unsigned)(y-SHAPE_Y)/SHAPE_H;
    if (row!=1) keeper_action(a,row ? row-1 : x<SHAPE_X+176 ? 0 : 6);
    return true;
}
