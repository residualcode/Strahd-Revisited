#include "men_underdark.h"
#include "men_final.h"
#include "campaign.h"
#include <string.h>

/* C+164a8, C+21910. Animation advances every fourth simulation tick.
   gate_clock counts thousandths of a tick at the same provisional 18 Hz
   as projectiles. Group zero disables its three plates on first entry. */
enum { GATE_END=32000 };
static void gate(MenMap *m,unsigned frame) {
    GdMap *map=&m->grid;
    unsigned entrance=44*map->width+24;
    map->cells[entrance]=(map->cells[entrance]&0xfdc0)|0x219;
    for (int face=0;face<4;face++) for (int i=0;i<4;i++) {
        int f=i<2?(frame>4?frame-4:0):(frame>4?4:frame);
        int base=m->wall_base+40+(i&1)*5;
        m->walls[24][face][i]=base+f;
        m->walls[25][face][i]=base+4-f;
    }
    if (frame==8) for (unsigned i=0;i<map->width*map->height;i++)
        if ((map->cells[i]&63)==24) map->cells[i]&=~63u;
}

void men_gate_begin(MenPlay *g) {
    g->state.gate_clock=0;
    gate(&g->map,0);
}

void men_gate_tick(MenPlay *g,uint64_t elapsed) {
    MenState *s=&g->state;
    if (s->level!=30 || !(s->triggers[30].disabled&1) || s->gate_clock>=GATE_END) return;
    unsigned prior=s->gate_clock/4000;
    s->gate_clock+=18*(elapsed>2000?2000:elapsed);
    if (s->gate_clock>GATE_END) s->gate_clock=GATE_END;
    if (s->gate_clock/4000!=prior) gate(&g->map,s->gate_clock/4000);
}

static void hide(MenMap *m,unsigned id) {
    for (unsigned i=0;i<m->grid.placement_count;i++) {
        GdPlacement *p=m->grid.placements+i;
        if (p->kind==GD_PLACEMENT_NPC && p->type_id==id) p->hidden=true;
    }
}

bool men_underdark_restore(MenMap *m,MenState *s) {
    if (s->gate_clock>GATE_END || s->poison>15) return false;
    if (m->level==24 && (s->quest&MEN_RESCUED)) {
        hide(m,57);
        hide(m,33);
    }
    if (m->level==33) {
        if (m->grid.width!=44 || m->grid.height!=28) return false;
        /* RES9 441 invokes actions 22 and 23 at distinct stages. */
        if (s->quest&MEN_SEARCH) m->grid.cells[18*44+21]&=~63u;
        if (s->quest&MEN_NECKLACE) m->grid.cells[15*44+27]&=~63u;
    }
    if (m->level==38 && (s->quest&MEN_FARE)) hide(m,59);
    if (m->level==42 && (!(s->quest&MEN_FREED) || (s->house&MEN_DISGUISE))) hide(m,34);
    /* C+1c5bf and C+1d3a4. The merchant and shop scenery change
       permanently after the attack on the Bazaar. */
    if (m->level==42 && (s->house&MEN_RAID)) {
        hide(m,61);
        for (unsigned i=0;i<m->grid.placement_count;i++) {
            GdPlacement *p=m->grid.placements+i;
            if (p->kind!=GD_PLACEMENT_AUXILIARY) continue;
            if (p->type_id==177) p->type_id=218;
            if (p->type_id==96) p->type_id=217;
        }
    }
    if (m->level==49 && (s->house&MEN_ADMITTED) && men_insignia(&s->ui)) hide(m,68);
    if (m->level!=30) return true;
    if (m->grid.width!=64 || m->grid.height!=64) return false;
    if (s->triggers[30].disabled&1) gate(m,s->gate_clock/4000);
    if (s->quest&MEN_AUDIENCE) hide(m,63);
    /* C+17a13, C+17a27. Feerus opens different walls on the two visits. */
    if (s->quest&MEN_HUNT) m->grid.cells[55*64+54]&=~63u;
    if (s->quest&MEN_FUNGUS) m->grid.cells[52*64+56]&=~63u;
    return true;
}

static bool page(MenState *s,int text,int speaker,int first,int second) {
    MenStory *r=&s->story;
    r->text=text;
    r->speaker=speaker;
    r->count=second?2:first?1:0;
    r->choice[0]=first;
    r->choice[1]=second;
    return true;
}

static bool say(MenState *s,int text,int speaker) {
    return page(s,text,speaker,0,0);
}

static bool script(MenData *d,int id,int base) {
    const uint8_t *r;
    size_t n;
    return men_record(d,9,369+id,&r,&n) && n>=14 && r[2]==39 && r[6]==25 &&
        r[8]+256*r[9]==base && r[10]==23;
}

/* C+275ee handles the type 10 wall event by dispatching
   conversation 23. Script 441 checks flag 85 before searching for 13. */
int *men_carried(MenUI *u,int item) {
    for (int i=0;i<4;i++) if (u->hero[i].name[0])
        for (int j=0;j<24;j++) if (u->hero[i].items[j]==item) return &u->hero[i].items[j];
    return NULL;
}

bool men_rock(MenPlay *g,int x,int y) {
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    if (s->level!=33) return false;
    const uint8_t *e=men_event(&g->map,x,y,10);
    if (!e || e[9]!=20 || !script(g->data,72,698)) return false;
    if (!(s->quest&MEN_NECKLACE)) {
        int *necklace=men_carried(u,13);
        if (!necklace)
            return page(s,MEN_TOPICS,72,698,men_matches(u,26)?700:men_matches(u,29)?701:
                        men_matches(u,30)?702:703);
        *necklace=-1;
        s->quest|=MEN_NECKLACE;
        men_underdark_restore(&g->map,s);
    }
    return say(s,712,-1);
}

/* Containers 25 and 26. C+114a9 looks up the 14-byte
   descriptor, then follows its item pointer in the second LE object.
   This CD chest starts with a single item. Keep the empty chest. */
void men_chest(MenPlay *g) {
    if (men_final_chest(g)) return;
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    const uint8_t *code,*box;
    size_t size;
    const char *msg="The party has no quest chest";
    bool necklace=men_carried(u,378) && (!(s->house&MEN_OPENED) || (s->quest&MEN_STONE));
    if (necklace || men_carried(u,379)) {
        const uint8_t *item=campaign_item(men_game(g->data),necklace?378:379);
        if (!item || item[47]!=1 || item[49]!=(necklace?25:26) ||
            !men_file(g->data,"CODE.2",&code,&size) || size!=650385) return;
        box=code+0x83324+0x8120+14*item[49];
        unsigned offset=box[5]+256*box[6];
        if (box[0]!=8 || box[7] || box[8] || offset!=(necklace?0x7ad2:0x7ae2)) return;
        int contents=code[0x83324+offset]+256*code[0x83324+offset+1];
        if (contents!=(necklace?12:11)) return;
        msg="The chest is empty";
        if (necklace?!(s->house&MEN_OPENED):!(s->quest&MEN_STONE)) {
            msg="Make room in this pack";
            MenHero *h=&u->hero[u->selected];
            for (int k=4;k<24;k++) if (h->hp>0 && h->items[k]<0) {
                h->items[k]=contents;
                if (necklace) s->house|=MEN_OPENED;
                else s->quest|=MEN_STONE;
                msg=necklace?"Recovered the necklace":"Recovered Borgenar's Stone";
                break;
            }
        }
    }
    snprintf(u->message,sizeof u->message,"%s",msg);
}

/* RES9 432 and 427. The branch targets, speaker predicates and item
   grants below are specific to the CD word programs. */
static int gems(MenUI *u) {
    int count=0;
    for (int i=0;i<4;i++) if (u->hero[i].name[0])
        for (int j=0;j<24;j++) count+=u->hero[i].items[j]==19;
    return count;
}

int men_insignia(const MenUI *u) {
    int count=0;
    for (int i=0;i<4;i++) if (u->hero[i].name[0])
        for (int j=0;j<24;j++) count+=u->hero[i].items[j]==90;
    return count;
}

static int introduction(const MenUI *u) {
    return men_matches(u,26)?671:men_matches(u,28)?672:673;
}

static int promise(const MenUI *u) {
    return men_matches(u,29)?676:men_matches(u,21)?677:678;
}

bool men_converse(MenPlay *g,int index) {
    if (men_final_converse(g,index)) return true;
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    int id=g->map.grid.placements[index].type_id;
    if (s->level==42 && id==71 && script(g->data,id,670)) {
        if (s->house&MEN_DISGUISE) return page(s,MEN_TOPICS,id,691,0);
        if (s->house&MEN_PROMISE) return page(s,MEN_TOPICS,id,s->quest&MEN_FREED?686:684,0);
        return page(s,MEN_TOPICS,id,670,introduction(u));
    }
    if (s->level==47 && id==64 && script(g->data,id,646))
        return page(s,MEN_TOPICS,id,s->house&MEN_DISGUISE?662:s->house&MEN_GUIDE?648:646,0);
    if (s->level==45 && id==83 && script(g->data,id,789))
        return s->house&MEN_DISGUISE?page(s,MEN_TOPICS,id,791,792):page(s,MEN_TOPICS,id,789,0);
    if (s->level==46 && id==80 && script(g->data,id,757)) {
        if (s->house&MEN_RETURNED) return page(s,MEN_TOPICS,id,778,0);
        if (men_carried(u,12)) return page(s,MEN_TOPICS,id,772,0);
        if (!(s->house&MEN_PASSWORD)) return page(s,MEN_TOPICS,id,757,0);
        if (!(s->house&MEN_GREETED)) return say(s,768,id);
        return page(s,MEN_TOPICS,id,765,0);
    }
    if (s->level==49 && id==68 && script(g->data,id,664))
        return s->house&MEN_PASSWORD?page(s,MEN_TOPICS,id,664,0):say(s,666,id);
    if (s->level==42 && id==61 && script(g->data,id,588)) {
        int greet=men_matches(u,19)?588:men_matches(u,23)?589:men_matches(u,21)?590:591;
        return page(s,MEN_TOPICS,61,greet,(s->quest&MEN_TRADE)?0:592);
    }
    if (s->level==44 && id==62 && script(g->data,id,611)) {
        if (s->quest&MEN_WISH) return say(s,635,-1);
        if (men_carried(u,112)) return page(s,MEN_TOPICS,62,625,626);
        return say(s,611,-1);
    }
    if (s->level==36 && id==60 && script(g->data,id,575))
        return page(s,MEN_TOPICS,60,575,576);
    if (s->level==38 && id==59 && script(g->data,id,568)) {
        if (gems(u)>=2) return say(s,573,-1);
        return say(s,men_matches(u,19)?568:men_matches(u,23)?569:men_matches(u,27)?570:571,-1);
    }
    if (s->level==24 && id==57 && script(g->data,id,531)) {
        bool gnome=men_matches(u,22);
        if (s->quest&MEN_OFFERED) return page(s,MEN_TOPICS,57,gnome?548:549,550);
        return page(s,MEN_TOPICS,57,gnome?531:532,gnome?533:men_matches(u,27)?534:535);
    }
    if (s->level==30 && id==63 && script(g->data,id,637))
        return say(s,men_matches(u,19)?637:men_matches(u,26)?638:men_matches(u,27)?639:640,-1);
    if (s->level==30 && id==58 && script(g->data,id,556)) {
        if (s->quest&MEN_FUNGUS) return say(s,566,-1);
        if (s->quest&MEN_HULK) return say(s,564,-1);
        return page(s,MEN_TOPICS,58,556,557);
    }
    return false;
}

static bool grant(MenUI *u,int item,int amount) {
    if (amount<1 || amount>3) return false;
    int *slots[3],count=0;
    for (int i=0;i<4 && count<amount;i++) {
        MenHero *h=u->hero+(u->selected+i)%4;
        if (h->hp>0) for (int k=4;k<24 && count<amount;k++)
            if (h->items[k]<0) slots[count++]=h->items+k;
    }
    if (count!=amount) return false;
    for (int i=0;i<amount;i++) *slots[i]=item;
    return true;
}

/* RES9 426, opcode 5. C+192cb offers replacement for a full party.
   Stage the change so pack capacity or a failed import loses no equipment. */
static bool recruit(MenPlay *g,int slot) {
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    if (slot==4) {
        page(s,MEN_REPLACE,57,1,2);
        s->story.count=3;
        return true;
    }
    MenHero old=u->hero[slot];
    memset(u->hero+slot,0,sizeof old);
    for (int k=0;k<24;k++) u->hero[slot].items[k]=-1;
    if (!men_ui_companion(u,g->data,slot,6)) {
        u->hero[slot]=old;
        snprintf(u->message,sizeof u->message,"Unable to recruit");
        return say(s,0,-1);
    }
    int *free_slots[80],n=0,needed=0;
    for (int j=0;j<4;j++) if (u->hero[j].name[0])
        for (int k=4;k<24;k++) if (u->hero[j].items[k]<0)
            free_slots[n++]=u->hero[j].items+k;
    if (old.name[0]) for (int k=0;k<24;k++) if (old.items[k]>=0) needed++;
    if (needed>n) {
        u->hero[slot]=old;
        snprintf(u->message,sizeof u->message,"Make room for the departing companion's equipment");
        return say(s,0,-1);
    }
    if (old.name[0]) for (int k=0;k<24;k++) if (old.items[k]>=0) *free_slots[--n]=old.items[k];
    s->armor[slot]=s->web_ms[slot]=0;
    g->ready[slot]=0;
    s->quest|=MEN_RESCUED;
    s->poison|=1u<<slot;
    hide(&g->map,57);
    hide(&g->map,33);
    u->selected=slot;
    snprintf(u->message,sizeof u->message,"Vlakverdling joins, poisoned");
    return say(s,0,-1);
}

static bool offer(MenState *s,int text) {
    page(s,text,57,536,men_matches(&s->ui,22)?538:539);
    s->story.choice[2]=540;
    s->story.count=3;
    return true;
}

bool men_answer(MenPlay *g,int choice) {
    MenState *s=&g->state;
    MenStory *r=&s->story;
    MenUI *u=&s->ui;
    if ((unsigned)choice>=3 || (r->count && (unsigned)choice>=(unsigned)r->count)) return true;
    switch (r->text) {
    /* RES9/440. Maznafein can only introduce the party on a return visit. */
    case 670: return say(s,679,71);
    case 679: return page(s,MEN_TOPICS,71,introduction(u),0);
    case 671: case 672: case 673: return say(s,680,71);
    case 680: return page(s,MEN_TOPICS,71,674,0);
    case 674: return say(s,681,71);
    case 681: return page(s,MEN_TOPICS,71,675,promise(u));
    case 675: return say(s,682,71);
    case 682: return page(s,MEN_TOPICS,71,promise(u),0);
    case 676: case 677: case 678: s->house|=MEN_PROMISE; return say(s,683,71);
    case 684: return say(s,685,71);
    case 686: return say(s,688,71);
    case 688: return say(s,689,34);
    case 689: return page(s,MEN_TOPICS,71,687,0);
    case 687: return say(s,690,71);
    case 690: s->house|=MEN_GUIDE; break;
    case 691: return say(s,693,71);
    case 693: return page(s,MEN_TOPICS,71,692,0);
    case 692: return say(s,694,71);
    case 694: s->house|=MEN_CONTACT; return page(s,MEN_TOPICS,71,695,0);
    case 695: return say(s,697,31);
    case 697:
        if (!(s->house&MEN_VERMULEAN)) {
            int *item=men_carried(u,15);
            if (item) *item=17;
            else if (!grant(u,17,1)) { snprintf(u->message,sizeof u->message,"Pack full"); break; }
            s->house|=MEN_VERMULEAN;
        }
        break;
    /* RES9/433. Opcode 36/24 changes the portraits as well as the
       branch on subsequent visits. Keep the underlying race and class. */
    case 646: return say(s,647,64);
    case 648: case 649: case 650: case 651: case 652: case 653: case 654:
        return say(s,r->text+7,64);
    case 655: return page(s,MEN_TOPICS,64,649,0);
    case 656: return page(s,MEN_TOPICS,64,650,0);
    case 657: return page(s,MEN_TOPICS,64,651,652);
    case 658: return page(s,MEN_TOPICS,64,652,0);
    case 659:
        s->house|=MEN_DISGUISE;
        return page(s,MEN_TOPICS,64,653,654);
    case 662: return say(s,663,64);
    /* RES9/452. The map is a real pack item. A full party must retry. */
    case 789: return say(s,790,83);
    case 791: return say(s,802,83);
    case 792: return say(s,803,83);
    case 803: return page(s,MEN_TOPICS,83,men_matches(u,26)?793:men_matches(u,28)?794:
                          men_matches(u,30)?795:797,0);
    case 793: case 794: case 795: case 797: return say(s,804,83);
    case 802: return page(s,MEN_TOPICS,83,s->house&MEN_MAP_GIVEN?799:798,792);
    case 798: return say(s,805,83);
    case 805:
        if (!grant(u,322,1)) { snprintf(u->message,sizeof u->message,"Pack full"); break; }
        s->house|=MEN_MAP_GIVEN;
        return page(s,MEN_TOPICS,83,799,801);
    case 799: return say(s,806,83);
    case 806: return page(s,MEN_TOPICS,83,800,0);
    case 800: return say(s,807,83);
    case 807: s->house|=MEN_PASSWORD; break;
    case 801: return say(s,808,83);
    /* RES9/449. Only the return of item 12 arms the patrol. */
    case 757: return say(s,761,80);
    case 761: s->house|=MEN_INQUIRY; return page(s,MEN_TOPICS,80,759,760);
    case 759: case 760: case 765: case 766: case 767: return say(s,r->text+4,80);
    case 768: s->house|=MEN_GREETED; return page(s,MEN_TOPICS,80,765,0);
    case 769: return page(s,MEN_TOPICS,80,766,s->house&MEN_INQUIRY?0:767);
    case 771: return page(s,MEN_TOPICS,80,766,0);
    case 770: s->house|=MEN_MANTLE; break;
    case 772: case 773: case 774: return say(s,r->text+3,80);
    case 775: {
        int *necklace=men_carried(u,12);
        if (!necklace) break;
        *necklace=-1;
        s->house|=MEN_RETURNED|MEN_MANTLE;
        return page(s,MEN_TOPICS,80,773,0);
    }
    case 776: return page(s,MEN_TOPICS,80,774,0);
    case 778: return say(s,779,80);
    case 664: return say(s,665,68);
    case 665: s->house|=MEN_ADMITTED; break;
    case 1003: case 1004:
    case 647: case 660: case 661: case 663: case 666: case 683: case 685:
    case 763: case 764: case 777: case 779: case 790: case 804: case 808: break;
    /* RES9/430 first offer. Remove all helm variants (C+19c5d)
       and exchange only when the complete reward fits. */
    case 588: case 589: case 590: case 591: return say(s,596,61);
    case 596:
        if (s->quest&MEN_TRADE) break;
        return page(s,MEN_TOPICS,61,592,0);
    case 592: return say(s,597,61);
    case 597: return page(s,MEN_TOPICS,61,593,0);
    case 593: return say(s,598,61);
    case 598: return page(s,MEN_TOPICS,61,594,595);
    case 594: return say(s,599,61);
    case 595: return say(s,600,61);
    case 600: break;
    case 599: {
        if (s->quest&MEN_TRADE) break;
        int *slots[3],count=0;
        for (int i=0;i<4 && count<3;i++) {
            MenHero *h=&u->hero[(u->selected+i)%4];
            for (int j=4;j<24 && count<3 && h->hp>0;j++)
                if (h->items[j]<0 || (h->items[j]>=163 && h->items[j]<=165))
                    slots[count++]=h->items+j;
        }
        if (count<3) {
            snprintf(u->message,sizeof u->message,"Make room for three items and return");
            break;
        }
        for (int i=163;i<=165;i++) {
            int *helm;
            while ((helm=men_carried(u,i))!=NULL) *helm=-1;
        }
        *slots[0]=112;
        *slots[1]=94;
        *slots[2]=96;
        s->quest|=MEN_TRADE;
        break;
    }
    /* RES9/431. Arriving with Galentha's box selects the second
       discourse. Jalynfein gives the Drider Wish scroll once. */
    case 611: return say(s,612,62);
    case 612: case 636: break;
    case 625: return say(s,630,62);
    case 630: return page(s,MEN_TOPICS,62,626,627);
    case 626: return say(s,631,62);
    case 631: return page(s,MEN_TOPICS,62,627,0);
    case 627: return say(s,632,62);
    case 632: return say(s,633,62);
    case 633: {
        int *box=men_carried(u,112);
        if (!box || (s->quest&MEN_WISH)) break;
        *box=318;
        s->quest|=MEN_WISH;
        return page(s,MEN_TOPICS,62,628,0);
    }
    case 628: return say(s,634,62);
    case 634: break;
    case 635: return say(s,636,62);
    /* RES9/444 words 0..166, returning directly to the overview.
       T748 describes the completed helm trade. */
    case 741: case 743: case 745: return say(s,r->text+1,12);
    case 742: case 744: case 746: case 751: case 753: return say(s,r->text+1,75);
    case 747: return say(s,s->quest&MEN_TRADE?748:749,-1);
    case 748: case 749: return say(s,750,75);
    case 750: case 752: return say(s,r->text+1,76);
    case 754: return say(s,755,12);
    case 755: break;
    /* RES9/429. Asking the price grants the scroll once (flag 84).
       The final reply gives directions to Ssar Tarell. */
    case 575: case 576: case 577: case 578: case 580: return say(s,r->text+6,60);
    case 581: return page(s,MEN_TOPICS,60,576,0);
    case 582: return page(s,MEN_TOPICS,60,577,0);
    case 583: return page(s,MEN_TOPICS,60,578,579);
    case 584: return page(s,MEN_TOPICS,60,579,0);
    case 579:
        if (!(s->quest&MEN_SCROLL)) {
            for (int i=0;i<4;i++) {
                MenHero *h=&u->hero[(u->selected+i)%4];
                if (h->hp<=0) continue;
                for (int j=4;j<24;j++) if (h->items[j]<0) {
                    h->items[j]=264;
                    s->quest|=MEN_SCROLL;
                    return say(s,585,60);
                }
            }
            snprintf(u->message,sizeof u->message,"Make room for the scroll and return");
            break;
        }
        return say(s,585,60);
    case 585: return page(s,MEN_TOPICS,60,580,0);
    case 586: case 967: break;
    /* RES9/428. Predicate -2 counts blue gems across the party.
       Keep the two removals atomic even on a restored dialogue page. */
    case 568: case 569: case 570: case 571: return say(s,572,59);
    case 572: break;
    case 573: return say(s,574,59);
    case 574:
        if (!(s->quest&MEN_FARE) && gems(u)>=2) {
            *men_carried(u,19)=-1;
            *men_carried(u,19)=-1;
            s->quest|=MEN_FARE;
        }
        break;
    case 637: case 638: case 639: case 640: return say(s,643,63);
    case 643: return say(s,s->quest&MEN_RESCUED?641:642,-1);
    case 641: case 642: return say(s,r->text==641?644:645,63);
    case 644: case 645:
        s->quest|=MEN_AUDIENCE;
        hide(&g->map,63);
        break;
    case MEN_REPLACE:
        if (choice==2) break;
        return recruit(g,choice+2);
    case MEN_TOPICS:
        return say(s,r->choice[choice],-1);
    case 531: case 532: return say(s,541,57);
    case 541: return say(s,542,57);
    case 542: return page(s,MEN_TOPICS,57,men_matches(u,22)?531:532,
                          men_matches(u,22)?533:men_matches(u,27)?534:535);
    case 533: case 534: case 535: return say(s,543,57);
    case 543: return page(s,MEN_TOPICS,57,536,537);
    case 536: return say(s,544,57);
    case 544: return s->quest&MEN_OFFERED?offer(s,MEN_TOPICS):page(s,MEN_TOPICS,57,536,537);
    case 537:
        s->quest|=MEN_OFFERED;
        return say(s,545,57);
    case 545: return offer(s,MEN_TOPICS);
    case 538: case 539: return say(s,546,57);
    case 540: return say(s,547,57);
    case 548: case 549: return say(s,551,57);
    case 550: return say(s,552,57);
    case 546: case 551:
        return recruit(g,!u->hero[2].name[0]?2:!u->hero[3].name[0]?3:4);
    case 547: case 552: break;
    case 556: return say(s,561,58);
    case 561: return page(s,MEN_TOPICS,58,557,0);
    case 557: return say(s,562,58);
    case 562: return page(s,MEN_TOPICS,58,men_matches(u,30)?558:men_matches(u,28)?559:560,0);
    case 558: case 559: case 560: return say(s,563,58);
    case 563: s->quest|=MEN_HUNT; break;
    case 564: return say(s,565,58);
    case 565:
        if (!(s->quest&MEN_FUNGUS)) {
            if (!grant(u,119,3)) {
                snprintf(u->message,sizeof u->message,"Make room for three doses and return");
                break;
            }
            s->quest|=MEN_FUNGUS;
            snprintf(u->message,sizeof u->message,"Received three lumps of fungus");
        }
        break;
    case 698: return say(s,699,72);
    case 699: return page(s,MEN_TOPICS,72,men_matches(u,26)?700:men_matches(u,29)?701:
                         men_matches(u,30)?702:703,0);
    case 700: case 701: case 702: case 703: return say(s,705,72);
    case 705: case 707: return page(s,MEN_TOPICS,72,706,708);
    case 706: return say(s,707,72);
    case 708: return say(s,709,72);
    case 709: return page(s,MEN_TOPICS,72,706,710);
    case 710: return say(s,711,72);
    case 711: s->quest|=MEN_SEARCH; break;
    case 712: return say(s,713,72);
    case 713: break;
    case 566: return say(s,567,58);
    case 567: break;
    default: return men_final_answer(g,choice);
    }
    men_underdark_restore(&g->map,s);
    return say(s,0,-1);
}

/* C+2c09a consumes item 119 and clears the user's poison status. */
void men_antidote(MenPlay *g) {
    MenState *s=&g->state;
    MenUI *u=&s->ui;
    MenHero *h=u->hero+u->selected;
    for (int k=0;k<24;k++) if (h->hp>0 && h->items[k]==119) {
        h->items[k]=-1;
        if ((s->poison&(1u<<u->selected)) && h->portrait>0) h->portrait--;
        s->poison&=~(1u<<u->selected);
        snprintf(u->message,sizeof u->message,"%.15s used the fungus",h->name);
        return;
    }
    snprintf(u->message,sizeof u->message,"No fungus in this pack");
}
